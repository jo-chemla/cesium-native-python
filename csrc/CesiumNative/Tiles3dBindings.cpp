#include "JsonConversions.h"
#include "NumpyConversions.h"

#include <CesiumTilesetJson/Asset.h>
#include <CesiumTilesetJson/Availability.h>
#include <CesiumTilesetJson/BoundingVolume.h>
#include <CesiumTilesetJson/Buffer.h>
#include <CesiumTilesetJson/BufferCesium.h>
#include <CesiumTilesetJson/BufferView.h>
#include <CesiumTilesetJson/Class.h>
#include <CesiumTilesetJson/ClassProperty.h>
#include <CesiumTilesetJson/ClassStatistics.h>
#include <CesiumTilesetJson/Content.h>
#include <CesiumTilesetJson/Enum.h>
#include <CesiumTilesetJson/EnumValue.h>
#include <CesiumTilesetJson/Extension3dTilesBoundingVolumeCylinder.h>
#include <CesiumTilesetJson/Extension3dTilesBoundingVolumeS2.h>
#include <CesiumTilesetJson/Extension3dTilesEllipsoid.h>
#include <CesiumTilesetJson/ExtensionContent3dTilesContentVoxels.h>
#include <CesiumTilesetJson/GroupMetadata.h>
#include <CesiumTilesetJson/ImplicitTiling.h>
#include <CesiumTilesetJson/MetadataEntity.h>
#include <CesiumTilesetJson/MetadataQuery.h>
#include <CesiumTilesetJson/Padding.h>
#include <CesiumTilesetJson/Properties.h>
#include <CesiumTilesetJson/PropertyStatistics.h>
#include <CesiumTilesetJson/PropertyTable.h>
#include <CesiumTilesetJson/PropertyTableProperty.h>
#include <CesiumTilesetJson/Schema.h>
#include <CesiumTilesetJson/Statistics.h>
#include <CesiumTilesetJson/Subtree.h>
#include <CesiumTilesetJson/Subtrees.h>
#include <CesiumTilesetJson/Tile.h>
#include <CesiumTilesetJson/Tileset.h>

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace py = pybind11;

void initTiles3dBindings(py::module& m) {
  py::class_<CesiumTilesetJson::BufferCesium>(m, "BufferCesium")
      .def(py::init<>())
      .def_property(
          "data",
          [](const CesiumTilesetJson::BufferCesium& self) {
            return CesiumPython::vectorToBytes(self.data);
          },
          [](CesiumTilesetJson::BufferCesium& self, const py::bytes& value) {
            self.data = CesiumPython::bytesToVector(value);
          });

  py::class_<CesiumTilesetJson::Buffer>(m, "Buffer")
      .def(py::init<>())
      .def_readwrite("cesium", &CesiumTilesetJson::Buffer::cesium)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Buffer::getSizeBytes);

  py::class_<CesiumTilesetJson::BoundingVolume>(m, "BoundingVolume")
      .def(py::init<>())
      .def_readwrite("box", &CesiumTilesetJson::BoundingVolume::box)
      .def_readwrite("region", &CesiumTilesetJson::BoundingVolume::region)
      .def_readwrite("sphere", &CesiumTilesetJson::BoundingVolume::sphere)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::BoundingVolume::getSizeBytes);

  py::class_<CesiumTilesetJson::EnumValue>(m, "EnumValue")
      .def(py::init<>())
      .def_readwrite("name", &CesiumTilesetJson::EnumValue::name)
      .def_readwrite("description", &CesiumTilesetJson::EnumValue::description)
      .def_readwrite("value", &CesiumTilesetJson::EnumValue::value)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::EnumValue::getSizeBytes);

  py::class_<CesiumTilesetJson::ClassProperty>(m, "ClassProperty")
      .def(py::init<>())
      .def_readwrite("name", &CesiumTilesetJson::ClassProperty::name)
      .def_readwrite("description", &CesiumTilesetJson::ClassProperty::description)
      .def_readwrite("type", &CesiumTilesetJson::ClassProperty::type)
      .def_readwrite(
          "component_type",
          &CesiumTilesetJson::ClassProperty::componentType)
      .def_readwrite("enum_type", &CesiumTilesetJson::ClassProperty::enumType)
      .def_readwrite("array", &CesiumTilesetJson::ClassProperty::array)
      .def_readwrite("count", &CesiumTilesetJson::ClassProperty::count)
      .def_readwrite("normalized", &CesiumTilesetJson::ClassProperty::normalized)
      .def_readwrite("offset", &CesiumTilesetJson::ClassProperty::offset)
      .def_readwrite("scale", &CesiumTilesetJson::ClassProperty::scale)
      .def_readwrite("max", &CesiumTilesetJson::ClassProperty::max)
      .def_readwrite("min", &CesiumTilesetJson::ClassProperty::min)
      .def_readwrite("required", &CesiumTilesetJson::ClassProperty::required)
      .def_readwrite("no_data", &CesiumTilesetJson::ClassProperty::noData)
      .def_readwrite(
          "default_property",
          &CesiumTilesetJson::ClassProperty::defaultProperty)
      .def_readwrite("semantic", &CesiumTilesetJson::ClassProperty::semantic)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::ClassProperty::getSizeBytes);

  py::class_<CesiumTilesetJson::PropertyTableProperty>(m, "PropertyTableProperty")
      .def(py::init<>())
      .def_readwrite("values", &CesiumTilesetJson::PropertyTableProperty::values)
      .def_readwrite(
          "array_offsets",
          &CesiumTilesetJson::PropertyTableProperty::arrayOffsets)
      .def_readwrite(
          "string_offsets",
          &CesiumTilesetJson::PropertyTableProperty::stringOffsets)
      .def_readwrite(
          "array_offset_type",
          &CesiumTilesetJson::PropertyTableProperty::arrayOffsetType)
      .def_readwrite(
          "string_offset_type",
          &CesiumTilesetJson::PropertyTableProperty::stringOffsetType)
      .def_readwrite("offset", &CesiumTilesetJson::PropertyTableProperty::offset)
      .def_readwrite("scale", &CesiumTilesetJson::PropertyTableProperty::scale)
      .def_readwrite("max", &CesiumTilesetJson::PropertyTableProperty::max)
      .def_readwrite("min", &CesiumTilesetJson::PropertyTableProperty::min)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::PropertyTableProperty::getSizeBytes);

  py::class_<CesiumTilesetJson::Class>(m, "Class")
      .def(py::init<>())
      .def_readwrite("name", &CesiumTilesetJson::Class::name)
      .def_readwrite("description", &CesiumTilesetJson::Class::description)
      .def_readwrite("properties", &CesiumTilesetJson::Class::properties)
      .def_readwrite("parent", &CesiumTilesetJson::Class::parent)
      .def_property_readonly("size_bytes", &CesiumTilesetJson::Class::getSizeBytes);

  py::class_<CesiumTilesetJson::Enum>(m, "Enum")
      .def(py::init<>())
      .def_readwrite("name", &CesiumTilesetJson::Enum::name)
      .def_readwrite("description", &CesiumTilesetJson::Enum::description)
      .def_readwrite("value_type", &CesiumTilesetJson::Enum::valueType)
      .def_readwrite("values", &CesiumTilesetJson::Enum::values)
      .def_property_readonly("size_bytes", &CesiumTilesetJson::Enum::getSizeBytes);

  py::class_<CesiumTilesetJson::MetadataEntity>(m, "MetadataEntity")
      .def(py::init<>())
      .def_readwrite(
          "class_property",
          &CesiumTilesetJson::MetadataEntity::classProperty)
      .def_readwrite("properties", &CesiumTilesetJson::MetadataEntity::properties)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::MetadataEntity::getSizeBytes);

  py::class_<CesiumTilesetJson::Availability>(m, "Availability")
      .def(py::init<>())
      .def_readwrite("bitstream", &CesiumTilesetJson::Availability::bitstream)
      .def_readwrite(
          "available_count",
          &CesiumTilesetJson::Availability::availableCount)
      .def_readwrite("constant", &CesiumTilesetJson::Availability::constant)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Availability::getSizeBytes);

  py::class_<CesiumTilesetJson::BufferView>(m, "BufferView")
      .def(py::init<>())
      .def_readwrite("buffer", &CesiumTilesetJson::BufferView::buffer)
      .def_readwrite("byte_offset", &CesiumTilesetJson::BufferView::byteOffset)
      .def_readwrite("byte_length", &CesiumTilesetJson::BufferView::byteLength)
      .def_readwrite("name", &CesiumTilesetJson::BufferView::name)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::BufferView::getSizeBytes);

  py::class_<CesiumTilesetJson::PropertyTable>(m, "PropertyTable")
      .def(py::init<>())
      .def_readwrite("name", &CesiumTilesetJson::PropertyTable::name)
      .def_readwrite(
          "class_property",
          &CesiumTilesetJson::PropertyTable::classProperty)
      .def_readwrite("count", &CesiumTilesetJson::PropertyTable::count)
      .def_readwrite("properties", &CesiumTilesetJson::PropertyTable::properties)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::PropertyTable::getSizeBytes);

  py::class_<CesiumTilesetJson::PropertyStatistics>(m, "PropertyStatistics")
      .def(py::init<>())
      .def_readwrite("min", &CesiumTilesetJson::PropertyStatistics::min)
      .def_readwrite("max", &CesiumTilesetJson::PropertyStatistics::max)
      .def_readwrite("mean", &CesiumTilesetJson::PropertyStatistics::mean)
      .def_readwrite("median", &CesiumTilesetJson::PropertyStatistics::median)
      .def_readwrite(
          "standard_deviation",
          &CesiumTilesetJson::PropertyStatistics::standardDeviation)
      .def_readwrite("variance", &CesiumTilesetJson::PropertyStatistics::variance)
      .def_readwrite("sum", &CesiumTilesetJson::PropertyStatistics::sum)
      .def_readwrite(
          "occurrences",
          &CesiumTilesetJson::PropertyStatistics::occurrences)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::PropertyStatistics::getSizeBytes);

  py::class_<CesiumTilesetJson::ClassStatistics>(m, "ClassStatistics")
      .def(py::init<>())
      .def_readwrite("count", &CesiumTilesetJson::ClassStatistics::count)
      .def_readwrite("properties", &CesiumTilesetJson::ClassStatistics::properties)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::ClassStatistics::getSizeBytes);

  py::class_<CesiumTilesetJson::Statistics>(m, "Statistics")
      .def(py::init<>())
      .def_readwrite("classes", &CesiumTilesetJson::Statistics::classes)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Statistics::getSizeBytes);

  py::class_<CesiumTilesetJson::Properties>(m, "Properties")
      .def(py::init<>())
      .def_readwrite("maximum", &CesiumTilesetJson::Properties::maximum)
      .def_readwrite("minimum", &CesiumTilesetJson::Properties::minimum)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Properties::getSizeBytes);

  py::class_<CesiumTilesetJson::GroupMetadata, CesiumTilesetJson::MetadataEntity>(
      m,
      "GroupMetadata")
      .def(py::init<>())
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::GroupMetadata::getSizeBytes);

  py::class_<CesiumTilesetJson::Asset>(m, "Asset")
      .def(py::init<>())
      .def_readwrite("version", &CesiumTilesetJson::Asset::version)
      .def_readwrite("tileset_version", &CesiumTilesetJson::Asset::tilesetVersion)
      .def_property_readonly("size_bytes", &CesiumTilesetJson::Asset::getSizeBytes);

  py::class_<CesiumTilesetJson::Subtrees>(m, "Subtrees")
      .def(py::init<>())
      .def_readwrite("uri", &CesiumTilesetJson::Subtrees::uri)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Subtrees::getSizeBytes);

  py::class_<CesiumTilesetJson::ImplicitTiling>(m, "ImplicitTiling")
      .def(py::init<>())
      .def_readwrite(
          "subdivision_scheme",
          &CesiumTilesetJson::ImplicitTiling::subdivisionScheme)
      .def_readwrite(
          "subtree_levels",
          &CesiumTilesetJson::ImplicitTiling::subtreeLevels)
      .def_readwrite(
          "available_levels",
          &CesiumTilesetJson::ImplicitTiling::availableLevels)
      .def_readwrite("subtrees", &CesiumTilesetJson::ImplicitTiling::subtrees)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::ImplicitTiling::getSizeBytes);

  py::class_<CesiumTilesetJson::Content>(m, "Content")
      .def(py::init<>())
      .def_readwrite("bounding_volume", &CesiumTilesetJson::Content::boundingVolume)
      .def_readwrite("uri", &CesiumTilesetJson::Content::uri)
      .def_readwrite("metadata", &CesiumTilesetJson::Content::metadata)
      .def_readwrite("group", &CesiumTilesetJson::Content::group)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Content::getSizeBytes);

  py::class_<CesiumTilesetJson::Extension3dTilesBoundingVolumeCylinder>(
      m,
      "Extension3dTilesBoundingVolumeCylinder")
      .def(py::init<>())
      .def_readwrite(
          "min_radius",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeCylinder::minRadius)
      .def_readwrite(
          "max_radius",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeCylinder::maxRadius)
      .def_readwrite(
          "height",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeCylinder::height)
      .def_readwrite(
          "min_angle",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeCylinder::minAngle)
      .def_readwrite(
          "max_angle",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeCylinder::maxAngle)
      .def_readwrite(
          "translation",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeCylinder::translation)
      .def_readwrite(
          "rotation",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeCylinder::rotation)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeCylinder::getSizeBytes);

  py::class_<CesiumTilesetJson::Extension3dTilesBoundingVolumeS2>(
      m,
      "Extension3dTilesBoundingVolumeS2")
      .def(py::init<>())
      .def_readwrite(
          "token",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeS2::token)
      .def_readwrite(
          "minimum_height",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeS2::minimumHeight)
      .def_readwrite(
          "maximum_height",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeS2::maximumHeight)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Extension3dTilesBoundingVolumeS2::getSizeBytes);

  py::class_<CesiumTilesetJson::Extension3dTilesEllipsoid>(
      m,
      "Extension3dTilesEllipsoid")
      .def(py::init<>())
      .def_readwrite("body", &CesiumTilesetJson::Extension3dTilesEllipsoid::body)
      .def_readwrite("radii", &CesiumTilesetJson::Extension3dTilesEllipsoid::radii)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Extension3dTilesEllipsoid::getSizeBytes);

  py::class_<CesiumTilesetJson::Padding>(m, "Padding")
      .def(py::init<>())
      .def_readwrite("before", &CesiumTilesetJson::Padding::before)
      .def_readwrite("after", &CesiumTilesetJson::Padding::after)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Padding::getSizeBytes);

  py::class_<CesiumTilesetJson::ExtensionContent3dTilesContentVoxels>(
      m,
      "ExtensionContent3dTilesContentVoxels")
      .def(py::init<>())
      .def_readwrite(
          "dimensions",
          &CesiumTilesetJson::ExtensionContent3dTilesContentVoxels::dimensions)
      .def_readwrite(
          "padding",
          &CesiumTilesetJson::ExtensionContent3dTilesContentVoxels::padding)
      .def_readwrite(
          "class_property",
          &CesiumTilesetJson::ExtensionContent3dTilesContentVoxels::classProperty)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::ExtensionContent3dTilesContentVoxels::getSizeBytes);

  py::class_<CesiumTilesetJson::Tile>(m, "Tile")
      .def(py::init<>())
      .def_readwrite("bounding_volume", &CesiumTilesetJson::Tile::boundingVolume)
      .def_readwrite(
          "viewer_request_volume",
          &CesiumTilesetJson::Tile::viewerRequestVolume)
      .def_readwrite("geometric_error", &CesiumTilesetJson::Tile::geometricError)
      .def_readwrite("refine", &CesiumTilesetJson::Tile::refine)
      .def_readwrite("transform", &CesiumTilesetJson::Tile::transform)
      .def_readwrite("content", &CesiumTilesetJson::Tile::content)
      .def_readwrite("contents", &CesiumTilesetJson::Tile::contents)
      .def_readwrite("metadata", &CesiumTilesetJson::Tile::metadata)
      .def_readwrite("implicit_tiling", &CesiumTilesetJson::Tile::implicitTiling)
      .def_readwrite("children", &CesiumTilesetJson::Tile::children)
      .def_property_readonly("size_bytes", &CesiumTilesetJson::Tile::getSizeBytes);

  py::class_<CesiumTilesetJson::Schema>(m, "Schema")
      .def(py::init<>())
      .def_readwrite("id", &CesiumTilesetJson::Schema::id)
      .def_readwrite("name", &CesiumTilesetJson::Schema::name)
      .def_readwrite("description", &CesiumTilesetJson::Schema::description)
      .def_readwrite("version", &CesiumTilesetJson::Schema::version)
      .def_readwrite("classes", &CesiumTilesetJson::Schema::classes)
      .def_readwrite("enums", &CesiumTilesetJson::Schema::enums)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Schema::getSizeBytes);

  py::class_<CesiumTilesetJson::Subtree>(m, "Subtree")
      .def(py::init<>())
      .def_readwrite("buffers", &CesiumTilesetJson::Subtree::buffers)
      .def_readwrite("buffer_views", &CesiumTilesetJson::Subtree::bufferViews)
      .def_readwrite("property_tables", &CesiumTilesetJson::Subtree::propertyTables)
      .def_readwrite(
          "tile_availability",
          &CesiumTilesetJson::Subtree::tileAvailability)
      .def_readwrite(
          "content_availability",
          &CesiumTilesetJson::Subtree::contentAvailability)
      .def_readwrite(
          "child_subtree_availability",
          &CesiumTilesetJson::Subtree::childSubtreeAvailability)
      .def_readwrite("tile_metadata", &CesiumTilesetJson::Subtree::tileMetadata)
      .def_readwrite(
          "content_metadata",
          &CesiumTilesetJson::Subtree::contentMetadata)
      .def_readwrite(
          "subtree_metadata",
          &CesiumTilesetJson::Subtree::subtreeMetadata)
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Subtree::getSizeBytes);

  py::class_<CesiumTilesetJson::Tileset>(m, "Tileset")
      .def(py::init<>())
      .def_readwrite("asset", &CesiumTilesetJson::Tileset::asset)
      .def_readwrite("properties", &CesiumTilesetJson::Tileset::properties)
      .def_readwrite("schema", &CesiumTilesetJson::Tileset::schema)
      .def_readwrite("schema_uri", &CesiumTilesetJson::Tileset::schemaUri)
      .def_readwrite("statistics", &CesiumTilesetJson::Tileset::statistics)
      .def_readwrite("groups", &CesiumTilesetJson::Tileset::groups)
      .def_readwrite("metadata", &CesiumTilesetJson::Tileset::metadata)
      .def_readwrite("geometric_error", &CesiumTilesetJson::Tileset::geometricError)
      .def_readwrite("root", &CesiumTilesetJson::Tileset::root)
      .def_readwrite("extensions_used", &CesiumTilesetJson::Tileset::extensionsUsed)
      .def_readwrite(
          "extensions_required",
          &CesiumTilesetJson::Tileset::extensionsRequired)
      .def("add_extension_used", &CesiumTilesetJson::Tileset::addExtensionUsed)
      .def(
          "add_extension_required",
          &CesiumTilesetJson::Tileset::addExtensionRequired)
      .def(
          "remove_extension_used",
          &CesiumTilesetJson::Tileset::removeExtensionUsed)
      .def(
          "remove_extension_required",
          &CesiumTilesetJson::Tileset::removeExtensionRequired)
      .def("is_extension_used", &CesiumTilesetJson::Tileset::isExtensionUsed)
      .def(
          "is_extension_required",
          &CesiumTilesetJson::Tileset::isExtensionRequired)
      .def(
          "for_each_tile",
          [](const CesiumTilesetJson::Tileset& self, const py::function& callback) {
            py::gil_scoped_release release;
            self.forEachTile([&callback](
                                 const CesiumTilesetJson::Tileset& tileset,
                                 const CesiumTilesetJson::Tile& tile,
                                 const glm::dmat4& transform,
                                 const std::string& /*refine*/) {
              py::gil_scoped_acquire acquire;
              callback(tileset, tile, CesiumPython::toNumpy(transform));
            });
          },
          py::arg("callback"),
          "Call callback(tileset, tile, transform) for every explicit tile.")
      .def(
          "for_each_content",
          [](const CesiumTilesetJson::Tileset& self, const py::function& callback) {
            py::gil_scoped_release release;
            self.forEachContent([&callback](
                                    const CesiumTilesetJson::Tileset& tileset,
                                    const CesiumTilesetJson::Tile& tile,
                                    const CesiumTilesetJson::Content& content,
                                    const glm::dmat4& transform,
                                    const std::string& /*refine*/) {
              py::gil_scoped_acquire acquire;
              callback(
                  tileset,
                  tile,
                  content,
                  CesiumPython::toNumpy(transform));
            });
          },
          py::arg("callback"),
          "Call callback(tileset, tile, content, transform) for every explicit "
          "tile content.")
      .def_property_readonly(
          "size_bytes",
          &CesiumTilesetJson::Tileset::getSizeBytes);

  // ---- FoundMetadataProperty -----------------------------------------------
  py::class_<CesiumTilesetJson::FoundMetadataProperty>(m, "FoundMetadataProperty")
      .def_property_readonly(
          "class_identifier",
          [](const CesiumTilesetJson::FoundMetadataProperty& self)
              -> const std::string& { return self.classIdentifier; })
      .def_property_readonly(
          "class_definition",
          [](const CesiumTilesetJson::FoundMetadataProperty& self)
              -> const CesiumTilesetJson::Class& { return self.classDefinition; },
          py::return_value_policy::reference_internal)
      .def_property_readonly(
          "property_identifier",
          [](const CesiumTilesetJson::FoundMetadataProperty& self)
              -> const std::string& { return self.propertyIdentifier; })
      .def_property_readonly(
          "property_definition",
          [](const CesiumTilesetJson::FoundMetadataProperty& self)
              -> const CesiumTilesetJson::ClassProperty& {
            return self.propertyDefinition;
          },
          py::return_value_policy::reference_internal)
      .def_property_readonly(
          "property_value",
          [](const CesiumTilesetJson::FoundMetadataProperty& self) -> py::object {
            return CesiumPython::jsonValueToPy(self.propertyValue);
          });

  // ---- MetadataQuery -------------------------------------------------------
  py::class_<CesiumTilesetJson::MetadataQuery>(m, "MetadataQuery")
      .def_static(
          "find_first_property_with_semantic",
          &CesiumTilesetJson::MetadataQuery::findFirstPropertyWithSemantic,
          py::arg("schema"),
          py::arg("entity"),
          py::arg("semantic"));
}
