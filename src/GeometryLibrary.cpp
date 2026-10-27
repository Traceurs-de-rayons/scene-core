#include "GeometryLibrary.hpp"

#include <cstring>

static uint64_t geometryHash(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices)
{
	uint64_t hash = 1469598103934665603ull;
	const auto mix = [&](const void* data, size_t bytes) {
		const auto* words = static_cast<const uint32_t*>(data);
		for (size_t i = 0; i < bytes / sizeof(uint32_t); ++i)
			hash = (hash ^ words[i]) * 1099511628211ull;
	};
	static_assert(sizeof(Vertex) % sizeof(uint32_t) == 0);
	mix(vertices.data(), vertices.size() * sizeof(Vertex));
	mix(indices.data(), indices.size() * sizeof(uint32_t));
	return hash;
}

static bool isMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices)
{
	if (vertices.empty() || indices.empty() || indices.size() % 3 != 0)
		return false;
	for (uint32_t index : indices)
		if (index >= vertices.size())
			return false;
	return true;
}

bool GeometryLibrary::loadModel(const std::string& name, Model model)
{
	ModelEntry& entry = models_[name];
	if (name.empty() || entry.loaded || model.meshes.empty())
		return false;

	// Kept whole (materials, textures, bones, clips), its meshes pointing into it: no copy. Its
	// meshes are named after it ("2_male:Body"), as everything the library keeps of a model.
	model.name = name;
	for (ModelMesh& mesh : model.meshes)
		mesh.name = name + ":" + mesh.name;
	entry.loaded = std::make_shared<const Model>(std::move(model));
	entry.pinned.clear();
	for (const ModelMesh& mesh : entry.loaded->meshes)
		entry.pinned.emplace_back(entry.loaded, &mesh);
	return true;
}

bool GeometryLibrary::loadMesh(const std::string& name, std::vector<Vertex> vertices, std::vector<uint32_t> indices)
{
	if (name.empty() || meshes_.count(name) || !isMesh(vertices, indices))
		return false;
	ModelMesh mesh;
	mesh.name = name;
	mesh.vertices = std::move(vertices);
	mesh.indices = std::move(indices);
	meshes_.emplace(name, std::make_shared<const ModelMesh>(std::move(mesh)));
	return true;
}

void GeometryLibrary::unload(const std::string& name)
{
	if (const auto it = models_.find(name); it != models_.end())
	{
		it->second.loaded.reset();
		it->second.pinned.clear();
	}
	meshes_.erase(name);
}

std::shared_ptr<void> GeometryLibrary::use(const std::string& name)
{
	std::shared_ptr<std::atomic<uint32_t>>& count = users_[name];
	if (!count)
		count = std::make_shared<std::atomic<uint32_t>>(0);
	++*count;
	// The token holds the counter, not the library: it may outlive both.
	return std::shared_ptr<void>(count.get(), [count](void*) { --*count; });
}

uint32_t GeometryLibrary::users(const std::string& name) const
{
	const auto it = users_.find(name);
	return it != users_.end() ? it->second->load() : 0;
}

std::shared_ptr<const Model> GeometryLibrary::model(const std::string& name) const
{
	const auto it = models_.find(name);
	return it != models_.end() ? it->second.loaded : nullptr;
}

std::shared_ptr<const ModelMesh> GeometryLibrary::mesh(const std::string& name) const
{
	const auto it = meshes_.find(name);
	return it != meshes_.end() ? it->second : nullptr;
}

std::vector<std::shared_ptr<const ModelMesh>> GeometryLibrary::geometry(const std::string& name) const
{
	if (const auto it = models_.find(name); it != models_.end() && it->second.loaded)
		return it->second.pinned;
	if (const auto it = meshes_.find(name); it != meshes_.end())
		return {it->second};
	return {};
}

std::shared_ptr<const ModelMesh> GeometryLibrary::modelMesh(const Model& model, size_t index)
{
	const ModelMesh& source = model.meshes[index];
	const auto same = [&](const std::shared_ptr<const ModelMesh>& kept) {
		return kept && kept->vertices.size() == source.vertices.size() && kept->indices.size() == source.indices.size();
	};

	ModelEntry& entry = models_[model.name];
	if (index < entry.pinned.size() && same(entry.pinned[index]))
		return entry.pinned[index];

	if (entry.instances.size() < model.meshes.size())
		entry.instances.resize(model.meshes.size());
	std::shared_ptr<const ModelMesh> kept = entry.instances[index].lock();
	if (!same(kept))
	{
		ModelMesh copy = source;
		copy.name = model.name + ":" + source.name; // "2_male:Body": what the copy is a mesh of
		kept = std::make_shared<const ModelMesh>(std::move(copy));
		entry.instances[index] = kept;
	}
	return kept;
}

std::shared_ptr<const ModelMesh> GeometryLibrary::sameMesh(const std::string& name, std::vector<Vertex> vertices, std::vector<uint32_t> indices)
{
	// Compared whole: the hash only finds the candidates.
	const uint64_t hash = geometryHash(vertices, indices);
	const auto [first, last] = sameMeshes_.equal_range(hash);
	for (auto it = first; it != last;)
	{
		std::shared_ptr<const ModelMesh> kept = it->second.lock();
		if (!kept)
		{
			it = sameMeshes_.erase(it);
			continue;
		}
		if (kept->indices == indices && kept->vertices.size() == vertices.size() &&
			std::memcmp(kept->vertices.data(), vertices.data(), vertices.size() * sizeof(Vertex)) == 0)
			return kept;
		++it;
	}

	ModelMesh mesh;
	mesh.name = name;
	mesh.vertices = std::move(vertices);
	mesh.indices = std::move(indices);
	auto made = std::make_shared<const ModelMesh>(std::move(mesh));
	sameMeshes_.emplace(hash, made);
	return made;
}
