#pragma once

#include "animation/Model.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// The geometry the scenes draw, shared by all of them (Scene::setLibrary()): a model or a mesh is
// kept once, whatever the number of scenes and of instances using it, and so goes once to the
// GPU. What is loaded by name (loadModel(), loadMesh()) stays until unload(), and any scene adds
// an instance of it by that name (Scene::addModel(), Scene::addMesh() taking a name). What a
// scene adds from its own data (a Model, vertices) is shared the same way, and lives as long as
// an instance holds it.
class GeometryLibrary
{
public:
	// `model` under `name` (its materials and textures are named after it in the scenes). False
	// when the name is taken or the model has no mesh.
	bool loadModel(const std::string& name, Model model);
	// A mesh under `name`: triangles into `vertices`. False when the name is taken or the mesh
	// is not one.
	bool loadMesh(const std::string& name, std::vector<Vertex> vertices, std::vector<uint32_t> indices);
	// Forgets the name; the instances already in the scenes keep their geometry.
	void unload(const std::string& name);

	// A user of `name`, for as long as the returned token lives (an asset made from it keeps one):
	// users() counts them, whatever happens to the asset (removed, its scene destroyed).
	std::shared_ptr<void> use(const std::string& name);
	uint32_t users(const std::string& name) const;

	std::shared_ptr<const Model> model(const std::string& name) const;
	std::shared_ptr<const ModelMesh> mesh(const std::string& name) const;
	// What is loaded under `name`: the geometry of each mesh of the model, or the mesh itself.
	std::vector<std::shared_ptr<const ModelMesh>> geometry(const std::string& name) const;

	// For the scenes. The geometry of mesh `index` of `model`, found by the name of the model:
	// the one loaded under that name, or the one of an instance still held, or a copy kept from now on.
	std::shared_ptr<const ModelMesh> modelMesh(const Model& model, size_t index);
	// The geometry of a mesh: the one of an identical mesh still held (same vertices and
	// indices), or this one, kept from now on.
	std::shared_ptr<const ModelMesh> sameMesh(const std::string& name, std::vector<Vertex> vertices, std::vector<uint32_t> indices);

private:
	struct ModelEntry
	{
		std::shared_ptr<const Model> loaded;					  // loadModel(): kept until unload()
		std::vector<std::shared_ptr<const ModelMesh>> pinned;	  // its meshes (pointing into `loaded`)
		std::vector<std::weak_ptr<const ModelMesh>> instances;	  // the geometry of an instance, otherwise
	};
	std::unordered_map<std::string, ModelEntry> models_;
	std::unordered_map<std::string, std::shared_ptr<const ModelMesh>> meshes_;		 // loadMesh()
	std::unordered_multimap<uint64_t, std::weak_ptr<const ModelMesh>> sameMeshes_; // sameMesh(), by a hash of the content
	std::unordered_map<std::string, std::shared_ptr<std::atomic<uint32_t>>> users_;	 // use(), by name
};
