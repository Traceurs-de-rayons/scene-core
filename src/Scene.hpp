#pragma once

#include "BVH.hpp"
#include "Texture.hpp"
#include "Material.hpp"
#include "Camera.hpp"
#include "Render.hpp"
#include "Environment.hpp"
#include "GeometryLibrary.hpp"
#include "asset/Asset.hpp"
#include "animation/Animation.hpp"

#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <vector>

using namespace cu::math;

// Who a piece of geometry is, for whoever keeps it on the GPU once for every draw sharing it:
// the geometry of a model shared by its instances (`shared`), or a mesh of its own (`mesh`, an
// id no other mesh ever gets).
struct GeometryKey
{
	const void* shared = nullptr;
	uint64_t mesh = 0;
	bool operator==(const GeometryKey&) const = default;
	auto operator<=>(const GeometryKey&) const = default;
};

struct DrawCallView
{
	uint32_t         verticesIndex;
	uint32_t         verticesCount;
	uint32_t         indicesIndex;
	uint32_t         indecesCount;
	const Material&  material;
	const Transform& transform;
	bool             visible = true;
	const std::vector<mat4>* bones = nullptr; // pose of a skinned asset, shared by its sub meshes
	bool             viewModel = false;
	// The asset drawn, and the geometry of the sub mesh: its vertices, their skin (empty, or one
	// per vertex) and its triangles. `owner` holds a shared geometry alive (null for a mesh of
	// its own): whoever keeps a copy of the pointer keeps the geometry, and its address.
	const std::string* asset = nullptr;
	GeometryKey geometry;
	const std::shared_ptr<const ModelMesh>* owner = nullptr;
	const std::vector<Vertex>* vertices = nullptr;
	const std::vector<VertexSkin>* skin = nullptr;
	const std::vector<uint32_t>* indices = nullptr;
};

// Closest intersection found by Scene::raycast().
struct RayHit
{
	std::string name;     // asset that was hit
	float       distance; // world-space distance from the ray origin
	vec3        position; // world-space hit point
};

struct SceneObject
{
	std::string 	name;
	void*       	data;
	AssetType		type;
	int				parent_index_;
};

class Scene
{

private:
	std::vector<SceneObject> scene_hierarchy_;

	std::unordered_map<std::string, Texture> textures_;
	std::unordered_map<std::string, Material> materials_;
	// Where the geometry of the models and meshes is kept, shared with the other scenes using the
	// same library: one of its own until setLibrary().
	std::shared_ptr<GeometryLibrary> library_ = std::make_shared<GeometryLibrary>();
	std::unordered_map<std::string, Asset> assets_;
	std::unordered_map<std::string, Camera> cameras_;

	Environment environment_;

	std::optional<RenderSettings> render_settings_;

	BVH tlas_;


	Material default_material_ = {};

	// Bumped whenever an asset is added or removed: GPU buffers built from an older version are stale.
	uint64_t structure_version_ = 0;

	friend class sceneIO::tdr::SceneLoader;

	void forEachSubMeshOf(const std::string& key, const Asset& asset, const std::function<void(const DrawCallView&)>& callback) const;

public:
	Scene() = default;
	Scene(Scene&&) = default;
	Scene& operator=(Scene&&) = default;
	~Scene() = default;

	uint32_t getVertexAmount();
	uint32_t getIndexAmount();
	void loadVertices(Vertex *buffer);
	void loadVerticesSSBO(VertexSSBO *buffer);
	// One entry per vertex, in the order of loadVertices(); zeros for what is not skinned.
	void loadVertexSkins(VertexSkin *buffer);
	void loadIndices(uint32_t *buffer);
	void loadHierarchy();

	void forEachSubMesh(std::function<void(const DrawCallView&)> callback) const;
	// The sub meshes of one asset, in the order the call above gives them.
	void forEachSubMesh(const std::string& name, std::function<void(const DrawCallView&)> callback) const;
	// The same walk, but a hidden asset is only counted: `hidden` gets the number of its sub
	// meshes, which take their places in the order, and nothing of them is looked up. For what
	// runs every frame over scenes that keep many assets hidden.
	void forEachVisibleSubMesh(const std::function<void(const DrawCallView&)>& visible, const std::function<void(size_t)>& hidden) const;

	// Adds `asset` under `name`. Returns nullptr if the name is empty or already taken.
	Asset* addAsset(const std::string& name, Asset&& asset);
	// The geometry library: give the same one to every scene that may draw the same models, so
	// that they are kept (and on the GPU) once. Before the first asset is added.
	void setLibrary(std::shared_ptr<GeometryLibrary> library) { library_ = std::move(library); }
	const std::shared_ptr<GeometryLibrary>& library() const { return library_; }

	// Adds an object made of one mesh: `indices` are triangles into `vertices`. A small mesh whose
	// vertices and indices are those of one already in a scene of the library shares its
	// geometry (the pools of the game add the same shape many times): it goes once to the GPU.
	Asset* addMesh(const std::string& name, std::vector<Vertex> vertices, std::vector<uint32_t> indices,
				   const std::string& material = "default");
	// Adds an object drawing the mesh loaded in the library under `mesh` (GeometryLibrary::loadMesh()).
	Asset* addMesh(const std::string& name, const std::string& mesh, const std::string& material = "default");
	// Adds an object drawing `geometry`, a mesh already kept somewhere (a mesh of a model, a mesh
	// shared by the other addMesh()): nothing is copied. A skinned one stands in its rest pose.
	Asset* addMesh(const std::string& name, std::shared_ptr<const ModelMesh> geometry, const std::string& material = "default");
	// Adds an instance of `model`, in its rest pose: every instance has its own pose
	// (Asset::setBoneMatrices()); the geometry, materials and textures are those of the first
	// instance added and shared by the others, so a model is found by its name and must not
	// change between two instances.
	Asset* addModel(const std::string& name, const Model& model);
	// Adds an instance of the model loaded in the library under `model` (GeometryLibrary::loadModel()).
	Asset* addModel(const std::string& name, const std::string& model);
	bool removeAsset(const std::string& name);

	// Adds `texture` under `name`. Returns nullptr if the name is empty or already taken.
	Texture* addTexture(const std::string& name, Texture&& texture);

	// Adds `material` under material.name. Returns nullptr if the name is empty or already taken.
	Material* addMaterial(const Material& material);
	// Shortcut: a material that is just a flat color.
	// `emission`: 0 = lit like any surface, 1 = glows with its own color (stylized render graphs only).
	Material* addColorMaterial(const std::string& name, const vec3& color, float emission = 0.0f);
	Material* getMaterial(const std::string& name);

	// Lights are assets: hide, show or remove them like any other. Directions are the way the light travels.
	Asset* addSun(const std::string& name, const vec3& direction, const vec3& color = vec3(1.0f),
				  float intensity = 1.0f, float angle = 0.53f);
	Asset* addDirectionalLight(const std::string& name, const vec3& direction, const vec3& color = vec3(1.0f),
							   float intensity = 1.0f);
	Asset* addPointLight(const std::string& name, const vec3& position, const vec3& color = vec3(1.0f),
						 float intensity = 1.0f);
	Asset* addSpotLight(const std::string& name, const vec3& position, const vec3& direction,
						const vec3& color = vec3(1.0f), float intensity = 1.0f, float angle = 45.0f, float blend = 0.15f);

	// Color shown where nothing is drawn (ignored when the environment is a skybox).
	void setBackgroundColor(const vec3& color) { environment_.env = color; }
	const Environment& getEnvironment() const { return environment_; }

	Asset* getAsset(const std::string& name);
	const Asset* getAsset(const std::string& name) const;
	bool hasAsset(const std::string& name) const { return assets_.find(name) != assets_.end(); }

	// Return false if no asset has that name.
	bool setAssetVisible(const std::string& name, bool visible);
	bool hideAsset(const std::string& name) { return setAssetVisible(name, false); }
	bool showAsset(const std::string& name) { return setAssetVisible(name, true); }
	bool isAssetVisible(const std::string& name) const;

	uint64_t getStructureVersion() const { return structure_version_; }

	// Closest visible object hit by the ray, tested triangle by triangle in world space.
	std::optional<RayHit> raycast(const vec3& origin, const vec3& direction) const;

	const std::unordered_map<std::string, Camera>& getCameras() const { return cameras_; }
	const std::unordered_map<std::string, Texture>& getTextures() const { return textures_; }
	std::unordered_map<std::string, Texture>& getTextures() { return textures_; }
	const std::unordered_map<std::string, Material>& getMaterials() const { return materials_; }
	const std::unordered_map<std::string, Asset>& getAssets() const { return assets_; }
	std::unordered_map<std::string, Asset>& getAssets() { return assets_; }
	const std::vector<SceneObject>& getSceneHierarchy() const { return scene_hierarchy_; }
	const Camera* getCamera(const std::string& name) const
	{
		auto it = cameras_.find(name);
		return it != cameras_.end() ? &it->second : nullptr;
	}
	const Camera* getDefaultCamera() const
	{
		return cameras_.empty() ? nullptr : &cameras_.begin()->second;
	}

};
