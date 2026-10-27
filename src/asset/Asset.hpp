#pragma once

#include "Mesh.hpp"
#include "utils/Transform.hpp"
#include "BVH.hpp"
#include "Primitive.hpp"

#include <stdint.h>
#include <vector>
#include <memory>
#include <optional>
#include <variant>
#include <unordered_map>

enum AssetType {
	AssetObject,
	AssetPrimitive,
	AssetInstance,
	Light,
	Sun,
};

namespace sceneIO::tdr { class SceneLoader; }

class Asset
{

private:
	struct ObjectData
	{
		std::vector<std::unique_ptr<Mesh>> meshes;
	};

	struct PrimitiveData
	{
		struct Plane
		{
			vec3 normal;
		};

		struct Sphere
		{
			float radius;
		};

		struct Cylinder
		{
			float radius;
			float height;
		};

		struct Cone
		{
			float radius;
			float height;
		};

		struct Hyperboloid
		{
			float height;
			float a;
			float b;
			float c;
			float shape;
		};

		std::variant<Plane, Sphere, Cylinder, Cone, Hyperboloid> primitive;
	};

	struct InstanceData
	{
		std::string parent_name;
	};

	struct LightData
	{
		struct Point
		{
			vec3 position;
		};

		struct Directional
		{
			vec3 direction;
		};

		struct Spot
		{
			vec3 position;
			vec3 direction = vec3(0.0f, -1.0f, 0.0f); // direction the light travels
			float angle = 45.0f; // full cone angle in degrees
			float blend = 0.15f; // fraction of the cone faded out at its edge (0 = hard edge)
		};

		std::string label;
		vec3 color = vec3(1.0f);
		float intensity = 1.0f;
		std::variant<Point, Directional, Spot> projection;
	};

	// Infinitely distant directional light (parallel rays, no position).
	struct SunData
	{
		vec3 direction = vec3(0.0f, -1.0f, 0.0f); // direction the light travels
		vec3 color = vec3(1.0f);
		float intensity = 1.0f;
		float angle = 0.53f; // apparent angular diameter in degrees, softens shadows (0 = hard)
	};

	std::string name_;
	std::string label_;

	std::variant<ObjectData, PrimitiveData, InstanceData, LightData, SunData> content_;

	std::string material_;
	Transform transform_;
	bool visible_ = true;
	std::unordered_map<std::string, std::string> materialOverrides_; // material of the meshes -> the one drawn instead
	std::vector<mat4> bones_; // one per Model::bones when the asset comes from a model
	// Counts the asset as a user of the name of the library it was made from, as long as it
	// lives (GeometryLibrary::use()): a name in use is not unloaded.
	std::shared_ptr<void> libraryUse_;
	bool viewModel_ = false;

	BVH blas_;
	uint32_t blasIndex_;

	friend void sceneIO::parser::parseObj(Asset& asset, std::istream& in,
										  sceneIO::parser::ObjErrorCollector& errors,
										  uint64_t startLine, uint64_t startColumn);
	friend class sceneIO::tdr::SceneLoader;
	friend class Scene;

public:
	Asset() {}
	Asset(Asset& other) = delete;
	Asset(Asset&& other) = default;
	Asset& operator=(Asset& other) = delete;
	Asset& operator=(Asset&& other) = default;
	~Asset() {}

	const std::string& getName() const { return name_; }
	const std::string& getLabel() const { return label_; }
	const std::string& getMaterial() const { return material_; }
	void setMaterial(const std::string& material) { material_ = material; }

	// Draws the sub meshes using `original` with `replacement` instead (a skin on one instance
	// of a model). Both are material names of the scene; an empty or unknown replacement gives
	// back the original. Changing it is cheap: no GPU buffer is rebuilt.
	void setMaterialOverride(const std::string& original, const std::string& replacement)
	{
		if (replacement.empty() || replacement == original)
			materialOverrides_.erase(original);
		else
			materialOverrides_[original] = replacement;
	}

	Transform& getTransform() { return transform_; }
	const Transform& getTransform() const { return transform_; }

	// A hidden asset stays in the scene but is not drawn (a hidden light is switched off).
	bool isVisible() const { return visible_; }
	void setVisible(bool visible) { visible_ = visible; }

	// Pose of an asset made from a Model: one matrix per Model::bones, as computed by
	// computeBoneMatrices(). Ignored unless the count matches.
	void setBoneMatrices(const std::vector<mat4>& matrices) { if (matrices.size() == bones_.size()) bones_ = matrices; }
	const std::vector<mat4>& getBoneMatrices() const { return bones_; }

	// A view model is what the player holds in first person (arms, weapon): it is drawn over
	// the rest of the scene so it never sinks into a wall, with the field of view given by
	// RasterCore::Camera::viewModelFovDegrees, and it casts no shadow. Its transform is relative
	// to the camera (+X right, +Y up, -Z forward), so it follows the view exactly.
	bool isViewModel() const { return viewModel_; }
	void setViewModel(bool viewModel) { viewModel_ = viewModel; }

	AssetType getType() const
	{
		if (std::holds_alternative<ObjectData>(content_))
			return AssetObject;
		if (std::holds_alternative<PrimitiveData>(content_))
			return AssetPrimitive;
		if (std::holds_alternative<InstanceData>(content_))
			return AssetInstance;
		if (std::holds_alternative<LightData>(content_))
			return AssetType::Light;
		return AssetType::Sun;
	}

	LightData* getLightData() { return std::get_if<LightData>(&content_); }
	const LightData* getLightData() const { return std::get_if<LightData>(&content_); }
	SunData* getSunData() { return std::get_if<SunData>(&content_); }
	const SunData* getSunData() const { return std::get_if<SunData>(&content_); }

};
