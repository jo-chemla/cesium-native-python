#include "HttpHeaderConversions.h"
#include "NumpyConversions.h"

#include <CesiumTilesetJson/BoundingVolume.h>
#include <CesiumTilesetJson/Subtree.h>
#include <CesiumTilesetJson/Tile.h>
#include <CesiumGltf/Model.h>
#include <CesiumGltfConverters/B3dmToGltfConverter.h>
#include <CesiumGltfConverters/BinaryToGltfConverter.h>
#include <CesiumGltfConverters/CmptToGltfConverter.h>
#include <CesiumGltfConverters/GltfConverterResult.h>
#include <CesiumGltfConverters/GltfConverterUtility.h>
#include <CesiumGltfConverters/GltfConverters.h>
#include <CesiumGltfConverters/I3dmToGltfConverter.h>
#include <Cesium3DTiles/ImplicitTilingUtilities.h>
#include <CesiumGltfConverters/PntsToGltfConverter.h>
#include <Cesium3DTiles/SubtreeAvailability.h>
#include <Cesium3DTiles/SubtreeInterop.h>
#include <Cesium3DTiles/TileBoundingVolumes.h>
#include <Cesium3DTiles/TileTransform.h>
#include <CesiumGltfConverters/registerAllConverterTypes.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <rapidjson/document.h>

#include <array>
#include <cctype>
#include <cstring>
#include <vector>

namespace py = pybind11;

namespace {

// cesium-native v0.67 dropped the content id of SubtreeAvailability (a
// subtree carries one content availability); the bindings keep the argument
// so that existing callers passing 0 still work.
void requireSingleContent(size_t contentId) {
  if (contentId != 0) {
    throw py::index_error(
        "content_id must be 0: SubtreeAvailability holds a single content "
        "availability since cesium-native v0.67");
  }
}

using CesiumPython::toDmat;
using CesiumPython::toDvec;
using CesiumPython::toNumpy;
using CesiumPython::toNumpyView;

using FutureGltfConverterResult =
    CesiumAsync::Future<CesiumGltfConverters::GltfConverterResult>;
using SharedFutureGltfConverterResult =
    CesiumAsync::SharedFuture<CesiumGltfConverters::GltfConverterResult>;
using FutureAssetFetcherResult =
    CesiumAsync::Future<CesiumGltfConverters::AssetFetcherResult>;
using SharedFutureAssetFetcherResult =
    CesiumAsync::SharedFuture<CesiumGltfConverters::AssetFetcherResult>;

CesiumGltfConverters::GltfConverters::ConverterFunction
converter_function_from_name(const std::string& converterName) {
  std::string key = converterName;
  for (char& ch : key) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  if (key == "binary" || key == "binarytogltfconverter" || key == "glb") {
    return &CesiumGltfConverters::BinaryToGltfConverter::convert;
  }
  if (key == "b3dm" || key == "b3dmtogltfconverter") {
    return &CesiumGltfConverters::B3dmToGltfConverter::convert;
  }
  if (key == "cmpt" || key == "cmpttogltfconverter") {
    return &CesiumGltfConverters::CmptToGltfConverter::convert;
  }
  if (key == "i3dm" || key == "i3dmtogltfconverter") {
    return &CesiumGltfConverters::I3dmToGltfConverter::convert;
  }
  if (key == "pnts" || key == "pntstogltfconverter") {
    return &CesiumGltfConverters::PntsToGltfConverter::convert;
  }

  throw py::value_error(
      "Unknown converter_name. Expected one of: binary, b3dm, cmpt, i3dm, "
      "pnts.");
}

py::object converterNameFromFunction(
    CesiumGltfConverters::GltfConverters::ConverterFunction converter) {
  if (!converter) {
    return py::none();
  }
  if (converter == &CesiumGltfConverters::BinaryToGltfConverter::convert) {
    return py::str("binary");
  }
  if (converter == &CesiumGltfConverters::B3dmToGltfConverter::convert) {
    return py::str("b3dm");
  }
  if (converter == &CesiumGltfConverters::CmptToGltfConverter::convert) {
    return py::str("cmpt");
  }
  if (converter == &CesiumGltfConverters::I3dmToGltfConverter::convert) {
    return py::str("i3dm");
  }
  if (converter == &CesiumGltfConverters::PntsToGltfConverter::convert) {
    return py::str("pnts");
  }
  return py::str("custom");
}

std::vector<CesiumGeometry::QuadtreeTileID> quadtree_children_to_vector(
    const Cesium3DTiles::QuadtreeChildren& children) {
  std::vector<CesiumGeometry::QuadtreeTileID> out;
  out.reserve(static_cast<size_t>(children.size()));
  for (const auto& child : children) {
    out.push_back(child);
  }
  return out;
}

std::vector<CesiumGeometry::OctreeTileID> octree_children_to_vector(
    const Cesium3DTiles::OctreeChildren& children) {
  std::vector<CesiumGeometry::OctreeTileID> out;
  out.reserve(static_cast<size_t>(children.size()));
  for (const auto& child : children) {
    out.push_back(child);
  }
  return out;
}

} // namespace

void initTiles3dContentBindings(py::module& m) {
  py::class_<FutureGltfConverterResult>(m, "FutureGltfConverterResult")
      .def(
          "wait",
          &FutureGltfConverterResult::wait,
          py::call_guard<py::gil_scoped_release>())
      .def(
          "wait_in_main_thread",
          &FutureGltfConverterResult::waitInMainThread,
          py::call_guard<py::gil_scoped_release>())
      .def("is_ready", &FutureGltfConverterResult::isReady)
      .def("share", [](FutureGltfConverterResult& self) {
        return std::move(self).share();
      });

  py::class_<SharedFutureGltfConverterResult>(
      m,
      "SharedFutureGltfConverterResult")
      .def(
          "wait",
          [](const SharedFutureGltfConverterResult& self) {
            return self.wait();
          },
          py::call_guard<py::gil_scoped_release>())
      .def(
          "wait_in_main_thread",
          &SharedFutureGltfConverterResult::waitInMainThread,
          py::call_guard<py::gil_scoped_release>())
      .def("is_ready", &SharedFutureGltfConverterResult::isReady);

  py::class_<FutureAssetFetcherResult>(m, "FutureAssetFetcherResult")
      .def(
          "wait",
          &FutureAssetFetcherResult::wait,
          py::call_guard<py::gil_scoped_release>())
      .def(
          "wait_in_main_thread",
          &FutureAssetFetcherResult::waitInMainThread,
          py::call_guard<py::gil_scoped_release>())
      .def("is_ready", &FutureAssetFetcherResult::isReady)
      .def("share", [](FutureAssetFetcherResult& self) {
        return std::move(self).share();
      });

  py::class_<SharedFutureAssetFetcherResult>(
      m,
      "SharedFutureAssetFetcherResult")
      .def(
          "wait",
          [](const SharedFutureAssetFetcherResult& self) {
            return self.wait();
          },
          py::call_guard<py::gil_scoped_release>())
      .def(
          "wait_in_main_thread",
          &SharedFutureAssetFetcherResult::waitInMainThread,
          py::call_guard<py::gil_scoped_release>())
      .def("is_ready", &SharedFutureAssetFetcherResult::isReady);

  py::class_<CesiumGltfConverters::AssetFetcher>(m, "AssetFetcher")
      .def(
          py::init<
              const CesiumAsync::AsyncSystem&,
              const std::shared_ptr<CesiumAsync::IAssetAccessor>&,
              const std::string&,
              const glm::dmat4,
              const std::vector<CesiumAsync::IAssetAccessor::THeader>&,
              CesiumGeometry::Axis>(),
          py::arg("async_system"),
          py::arg("asset_accessor"),
          py::arg("base_url"),
          py::arg("tile_transform"),
          py::arg("request_headers"),
          py::arg("up_axis"))
      .def(
          py::init([](const CesiumAsync::AsyncSystem& asyncSystem,
                      const std::shared_ptr<CesiumAsync::IAssetAccessor>&
                          pAssetAccessor,
                      const std::string& baseUrl,
                      const py::object& tileTransform,
                      const py::dict& requestHeaders,
                      CesiumGeometry::Axis upAxis) {
            return CesiumGltfConverters::AssetFetcher(
                asyncSystem,
                pAssetAccessor,
                baseUrl,
                toDmat<4>(tileTransform),
                CesiumPython::dictToHeaderPairs(requestHeaders),
                upAxis);
          }),
          py::arg("async_system"),
          py::arg("asset_accessor"),
          py::arg("base_url"),
          py::arg("tile_transform"),
          py::arg("request_headers") = py::dict(),
          py::arg("up_axis") = CesiumGeometry::Axis::Y)
      .def(
          "get",
          &CesiumGltfConverters::AssetFetcher::get,
          py::arg("relative_url"))
      .def_readwrite(
          "async_system",
          &CesiumGltfConverters::AssetFetcher::asyncSystem)
      .def_readwrite(
          "asset_accessor",
          &CesiumGltfConverters::AssetFetcher::pAssetAccessor)
      .def_readwrite("base_url", &CesiumGltfConverters::AssetFetcher::baseUrl)
      .def_property(
          "tile_transform",
          [](const CesiumGltfConverters::AssetFetcher& self) {
            py::handle base =
                py::cast(&self, py::return_value_policy::reference);
            return toNumpyView(self.tileTransform, base);
          },
          [](CesiumGltfConverters::AssetFetcher& self,
             const py::object& values) {
            self.tileTransform = toDmat<4>(values);
          })
      .def_property(
          "request_headers",
          [](const CesiumGltfConverters::AssetFetcher& self) {
            return CesiumPython::headerPairsToPyDict(self.requestHeaders);
          },
          [](CesiumGltfConverters::AssetFetcher& self,
             const py::dict& headers) {
            self.requestHeaders = CesiumPython::dictToHeaderPairs(headers);
          })
      .def_readwrite("up_axis", &CesiumGltfConverters::AssetFetcher::upAxis);

  py::class_<CesiumGltfConverters::AssetFetcherResult>(m, "AssetFetcherResult")
      .def(py::init<>())
      .def_property(
          "bytes",
          [](const CesiumGltfConverters::AssetFetcherResult& self) {
            py::handle base =
                py::cast(&self, py::return_value_policy::reference);
            return CesiumPython::bytesToNumpyView(
                reinterpret_cast<const std::byte*>(self.bytes.data()),
                self.bytes.size(),
                base);
          },
          [](CesiumGltfConverters::AssetFetcherResult& self,
             const py::bytes& bytes) {
            self.bytes = CesiumPython::bytesToVector(bytes);
          })
      .def_readwrite(
          "error_list",
          &CesiumGltfConverters::AssetFetcherResult::errorList);

  py::class_<CesiumGltfConverters::GltfConverterResult>(
      m,
      "GltfConverterResult")
      .def(py::init<>())
      .def_readwrite("model", &CesiumGltfConverters::GltfConverterResult::model)
      .def_readwrite(
          "errors",
          &CesiumGltfConverters::GltfConverterResult::errors);

  py::class_<CesiumGltfConverters::BinaryToGltfConverter>(
      m,
      "BinaryToGltfConverter")
      .def_static(
          "convert",
          [](const py::bytes& gltfBinary,
             const CesiumGltfReader::GltfReaderOptions& options,
             const CesiumGltfConverters::AssetFetcher& assetFetcher) {
            std::vector<std::byte> content =
                CesiumPython::bytesToVector(gltfBinary);
            return CesiumGltfConverters::BinaryToGltfConverter::convert(
                std::span<const std::byte>(content.data(), content.size()),
                options,
                assetFetcher);
          },
          py::arg("gltf_binary"),
          py::arg("options"),
          py::arg("asset_fetcher"));

  py::class_<CesiumGltfConverters::B3dmToGltfConverter>(
      m,
      "B3dmToGltfConverter")
      .def_static(
          "convert",
          [](const py::bytes& b3dmBinary,
             const CesiumGltfReader::GltfReaderOptions& options,
             const CesiumGltfConverters::AssetFetcher& assetFetcher) {
            std::vector<std::byte> content =
                CesiumPython::bytesToVector(b3dmBinary);
            return CesiumGltfConverters::B3dmToGltfConverter::convert(
                std::span<const std::byte>(content.data(), content.size()),
                options,
                assetFetcher);
          },
          py::arg("b3dm_binary"),
          py::arg("options"),
          py::arg("asset_fetcher"));

  py::class_<CesiumGltfConverters::CmptToGltfConverter>(
      m,
      "CmptToGltfConverter")
      .def_static(
          "convert",
          [](const py::bytes& cmptBinary,
             const CesiumGltfReader::GltfReaderOptions& options,
             const CesiumGltfConverters::AssetFetcher& assetFetcher) {
            std::vector<std::byte> content =
                CesiumPython::bytesToVector(cmptBinary);
            return CesiumGltfConverters::CmptToGltfConverter::convert(
                std::span<const std::byte>(content.data(), content.size()),
                options,
                assetFetcher);
          },
          py::arg("cmpt_binary"),
          py::arg("options"),
          py::arg("asset_fetcher"));

  py::class_<CesiumGltfConverters::I3dmToGltfConverter>(
      m,
      "I3dmToGltfConverter")
      .def_static(
          "convert",
          [](const py::bytes& instancesBinary,
             const CesiumGltfReader::GltfReaderOptions& options,
             const CesiumGltfConverters::AssetFetcher& assetFetcher) {
            std::vector<std::byte> content =
                CesiumPython::bytesToVector(instancesBinary);
            return CesiumGltfConverters::I3dmToGltfConverter::convert(
                std::span<const std::byte>(content.data(), content.size()),
                options,
                assetFetcher);
          },
          py::arg("instances_binary"),
          py::arg("options"),
          py::arg("asset_fetcher"));

  py::class_<CesiumGltfConverters::PntsToGltfConverter>(
      m,
      "PntsToGltfConverter")
      .def_static(
          "convert",
          [](const py::bytes& pntsBinary,
             const CesiumGltfReader::GltfReaderOptions& options,
             const CesiumGltfConverters::AssetFetcher& assetFetcher) {
            std::vector<std::byte> content =
                CesiumPython::bytesToVector(pntsBinary);
            return CesiumGltfConverters::PntsToGltfConverter::convert(
                std::span<const std::byte>(content.data(), content.size()),
                options,
                assetFetcher);
          },
          py::arg("pnts_binary"),
          py::arg("options"),
          py::arg("asset_fetcher"));

  py::class_<CesiumGltfConverters::GltfConverters>(m, "GltfConverters")
      .def_static(
          "register_magic",
          [](const std::string& magic, const std::string& converterName) {
            CesiumGltfConverters::GltfConverters::registerMagic(
                magic,
                converter_function_from_name(converterName));
          },
          py::arg("magic"),
          py::arg("converter_name"))
      .def_static(
          "register_file_extension",
          [](const std::string& fileExtension,
             const std::string& converterName) {
            CesiumGltfConverters::GltfConverters::registerFileExtension(
                fileExtension,
                converter_function_from_name(converterName));
          },
          py::arg("file_extension"),
          py::arg("converter_name"))
      .def_static(
          "converter_by_file_extension",
          [](const std::string& filePath) {
            return converterNameFromFunction(
                CesiumGltfConverters::GltfConverters::
                    getConverterByFileExtension(filePath));
          },
          py::arg("file_path"))
      .def_static(
          "converter_by_magic",
          [](const py::bytes& content) {
            std::vector<std::byte> bytes = CesiumPython::bytesToVector(content);
            return converterNameFromFunction(
                CesiumGltfConverters::GltfConverters::getConverterByMagic(
                    std::span<const std::byte>(bytes.data(), bytes.size())));
          },
          py::arg("content"))
      .def_static(
          "convert",
          [](const std::string& filePath,
             const py::bytes& content,
             const CesiumGltfReader::GltfReaderOptions& options,
             const CesiumGltfConverters::AssetFetcher& assetFetcher) {
            std::vector<std::byte> bytes = CesiumPython::bytesToVector(content);
            return CesiumGltfConverters::GltfConverters::convert(
                filePath,
                std::span<const std::byte>(bytes.data(), bytes.size()),
                options,
                assetFetcher);
          },
          py::arg("file_path"),
          py::arg("content"),
          py::arg("options"),
          py::arg("asset_fetcher"))
      .def_static(
          "convert",
          [](const py::bytes& content,
             const CesiumGltfReader::GltfReaderOptions& options,
             const CesiumGltfConverters::AssetFetcher& assetFetcher) {
            std::vector<std::byte> bytes = CesiumPython::bytesToVector(content);
            return CesiumGltfConverters::GltfConverters::convert(
                std::span<const std::byte>(bytes.data(), bytes.size()),
                options,
                assetFetcher);
          },
          py::arg("content"),
          py::arg("options"),
          py::arg("asset_fetcher"));

  m.def(
      "create_buffer_in_gltf",
      [](CesiumGltf::Model& gltf, const py::bytes& buffer) {
        return CesiumGltfConverters::GltfConverterUtility::createBufferInGltf(
            gltf,
            CesiumPython::bytesToVector(buffer));
      },
      py::arg("gltf"),
      py::arg("buffer") = py::bytes());

  m.def(
      "create_buffer_view_in_gltf",
      &CesiumGltfConverters::GltfConverterUtility::createBufferViewInGltf,
      py::arg("gltf"),
      py::arg("buffer_id"),
      py::arg("byte_length"),
      py::arg("byte_stride"));

  m.def(
      "create_accessor_in_gltf",
      &CesiumGltfConverters::GltfConverterUtility::createAccessorInGltf,
      py::arg("gltf"),
      py::arg("buffer_view_id"),
      py::arg("component_type"),
      py::arg("count"),
      py::arg("type"));

  m.def(
      "apply_rtc_to_nodes",
      [](CesiumGltf::Model& gltf, const py::object& rtc) {
        CesiumGltfConverters::GltfConverterUtility::applyRtcToNodes(
            gltf,
            toDvec<3>(rtc));
      },
      py::arg("gltf"),
      py::arg("rtc"));

  m.def(
      "parse_offset_for_semantic",
      [](const std::string& json, const std::string& semantic) {
        rapidjson::Document document;
        document.Parse(json.c_str());
        if (document.HasParseError()) {
          throw py::value_error("Invalid JSON input.");
        }

        CesiumUtility::ErrorList errorList;
        std::optional<uint32_t> offset =
            CesiumGltfConverters::GltfConverterUtility::parseOffsetForSemantic(
                document,
                semantic.c_str(),
                errorList);

        py::dict out;
        out["offset"] = offset ? py::cast(*offset) : py::none();
        out["errors"] = py::cast(errorList);
        return out;
      },
      py::arg("json"),
      py::arg("semantic"));

  m.def(
      "parse_array_value_dvec3",
      [](const std::string& json, const std::string& name) -> py::object {
        rapidjson::Document document;
        document.Parse(json.c_str());
        if (document.HasParseError()) {
          throw py::value_error("Invalid JSON input.");
        }

        std::optional<glm::dvec3> value =
            CesiumGltfConverters::GltfConverterUtility::parseArrayValueDVec3(
                document,
                name.c_str());
        if (!value) {
          return py::none();
        }
        return toNumpy(*value);
      },
      py::arg("json"),
      py::arg("name"));

  py::enum_<Cesium3DTiles::ImplicitTileSubdivisionScheme>(
      m,
      "ImplicitTileSubdivisionScheme")
      .value(
          "Quadtree",
          Cesium3DTiles::ImplicitTileSubdivisionScheme::Quadtree)
      .value(
          "Octree",
          Cesium3DTiles::ImplicitTileSubdivisionScheme::Octree)
      .export_values();

  py::class_<
      Cesium3DTiles::SubtreeAvailability::SubtreeConstantAvailability>(
      m,
      "SubtreeConstantAvailability")
      .def(py::init<>())
      .def_readwrite(
          "constant",
          &Cesium3DTiles::SubtreeAvailability::
              SubtreeConstantAvailability::constant);

  py::class_<Cesium3DTiles::SubtreeAvailability>(
      m,
      "SubtreeAvailability")
      .def_static(
          "from_subtree",
          [](Cesium3DTiles::ImplicitTileSubdivisionScheme
                 subdivisionScheme,
             uint32_t levelsInSubtree,
             const CesiumTilesetJson::Subtree& subtree)
              -> std::optional<Cesium3DTiles::SubtreeAvailability> {
            // cesium-native returns a Result since v0.67; None on failure,
            // as before
            return std::move(Cesium3DTiles::SubtreeAvailability::fromSubtree(
                                 subdivisionScheme,
                                 levelsInSubtree,
                                 CesiumTilesetJson::Subtree(subtree))
                                 .value);
          },
          py::arg("subdivision_scheme"),
          py::arg("levels_in_subtree"),
          py::arg("subtree"))
      .def_static(
          "from_gltf",
          [](Cesium3DTiles::ImplicitTileSubdivisionScheme
                 subdivisionScheme,
             uint32_t levelsInSubtree,
             const CesiumGltf::Model& model)
              -> std::optional<Cesium3DTiles::SubtreeAvailability> {
            return std::move(Cesium3DTiles::SubtreeAvailability::fromGltf(
                                 subdivisionScheme,
                                 levelsInSubtree,
                                 CesiumGltf::Model(model))
                                 .value);
          },
          py::arg("subdivision_scheme"),
          py::arg("levels_in_subtree"),
          py::arg("model"),
          "Availability from a glTF 2.1 subtree (3DTILES_subtree); None when "
          "the model is not a valid subtree.")
      .def_static(
          "create_empty",
          [](Cesium3DTiles::ImplicitTileSubdivisionScheme
                 subdivisionScheme,
             uint32_t levelsInSubtree,
             bool setTilesAvailable) {
            auto result = Cesium3DTiles::SubtreeAvailability::createEmpty(
                subdivisionScheme,
                levelsInSubtree,
                setTilesAvailable);
            if (!result.value) {
              throw std::runtime_error(
                  "SubtreeAvailability.create_empty failed: " +
                  CesiumUtility::joinToString(result.errors.errors, "; "));
            }
            return std::move(*result.value);
          },
          py::arg("subdivision_scheme"),
          py::arg("levels_in_subtree"),
          py::arg("set_tiles_available"))
      .def(
          "is_tile_available",
          py::overload_cast<
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::SubtreeAvailability::isTileAvailable,
              py::const_),
          py::arg("subtree_id"),
          py::arg("tile_id"))
      .def(
          "is_tile_available",
          py::overload_cast<
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::SubtreeAvailability::isTileAvailable,
              py::const_),
          py::arg("subtree_id"),
          py::arg("tile_id"))
      .def(
          "is_tile_available",
          py::overload_cast<uint32_t, uint64_t>(
              &Cesium3DTiles::SubtreeAvailability::isTileAvailable,
              py::const_),
          py::arg("relative_tile_level"),
          py::arg("relative_tile_morton_id"))
      .def(
          "set_tile_available",
          py::overload_cast<
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeometry::QuadtreeTileID&,
              bool>(
              &Cesium3DTiles::SubtreeAvailability::setTileAvailable),
          py::arg("subtree_id"),
          py::arg("tile_id"),
          py::arg("is_available"))
      .def(
          "set_tile_available",
          py::overload_cast<
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeometry::OctreeTileID&,
              bool>(
              &Cesium3DTiles::SubtreeAvailability::setTileAvailable),
          py::arg("subtree_id"),
          py::arg("tile_id"),
          py::arg("is_available"))
      .def(
          "set_tile_available",
          py::overload_cast<uint32_t, uint64_t, bool>(
              &Cesium3DTiles::SubtreeAvailability::setTileAvailable),
          py::arg("relative_tile_level"),
          py::arg("relative_tile_morton_id"),
          py::arg("is_available"))
      .def(
          "is_content_available",
          [](const Cesium3DTiles::SubtreeAvailability& self,
             const CesiumGeometry::QuadtreeTileID& subtreeId,
             const CesiumGeometry::QuadtreeTileID& tileId,
             size_t contentId) {
            requireSingleContent(contentId);
            return self.isContentAvailable(subtreeId, tileId);
          },
          py::arg("subtree_id"),
          py::arg("tile_id"),
          py::arg("content_id") = 0)
      .def(
          "is_content_available",
          [](const Cesium3DTiles::SubtreeAvailability& self,
             const CesiumGeometry::OctreeTileID& subtreeId,
             const CesiumGeometry::OctreeTileID& tileId,
             size_t contentId) {
            requireSingleContent(contentId);
            return self.isContentAvailable(subtreeId, tileId);
          },
          py::arg("subtree_id"),
          py::arg("tile_id"),
          py::arg("content_id") = 0)
      .def(
          "is_content_available",
          [](const Cesium3DTiles::SubtreeAvailability& self,
             uint32_t relativeTileLevel,
             uint64_t relativeTileMortonId,
             size_t contentId) {
            requireSingleContent(contentId);
            return self.isContentAvailable(
                relativeTileLevel,
                relativeTileMortonId);
          },
          py::arg("relative_tile_level"),
          py::arg("relative_tile_morton_id"),
          py::arg("content_id") = 0)
      .def(
          "set_content_available",
          [](Cesium3DTiles::SubtreeAvailability& self,
             const CesiumGeometry::QuadtreeTileID& subtreeId,
             const CesiumGeometry::QuadtreeTileID& tileId,
             size_t contentId,
             bool isAvailable) {
            requireSingleContent(contentId);
            self.setContentAvailable(subtreeId, tileId, isAvailable);
          },
          py::arg("subtree_id"),
          py::arg("tile_id"),
          py::arg("content_id"),
          py::arg("is_available"))
      .def(
          "set_content_available",
          [](Cesium3DTiles::SubtreeAvailability& self,
             const CesiumGeometry::QuadtreeTileID& subtreeId,
             const CesiumGeometry::QuadtreeTileID& tileId,
             bool isAvailable) {
            self.setContentAvailable(subtreeId, tileId, isAvailable);
          },
          py::arg("subtree_id"),
          py::arg("tile_id"),
          py::arg("is_available"))
      .def(
          "set_content_available",
          [](Cesium3DTiles::SubtreeAvailability& self,
             const CesiumGeometry::OctreeTileID& subtreeId,
             const CesiumGeometry::OctreeTileID& tileId,
             size_t contentId,
             bool isAvailable) {
            requireSingleContent(contentId);
            self.setContentAvailable(subtreeId, tileId, isAvailable);
          },
          py::arg("subtree_id"),
          py::arg("tile_id"),
          py::arg("content_id"),
          py::arg("is_available"))
      .def(
          "set_content_available",
          [](Cesium3DTiles::SubtreeAvailability& self,
             const CesiumGeometry::OctreeTileID& subtreeId,
             const CesiumGeometry::OctreeTileID& tileId,
             bool isAvailable) {
            self.setContentAvailable(subtreeId, tileId, isAvailable);
          },
          py::arg("subtree_id"),
          py::arg("tile_id"),
          py::arg("is_available"))
      .def(
          "set_content_available",
          [](Cesium3DTiles::SubtreeAvailability& self,
             uint32_t relativeTileLevel,
             uint64_t relativeTileMortonId,
             size_t contentId,
             bool isAvailable) {
            requireSingleContent(contentId);
            self.setContentAvailable(
                relativeTileLevel,
                relativeTileMortonId,
                isAvailable);
          },
          py::arg("relative_tile_level"),
          py::arg("relative_tile_morton_id"),
          py::arg("content_id"),
          py::arg("is_available"))
      .def(
          "set_content_available",
          [](Cesium3DTiles::SubtreeAvailability& self,
             uint32_t relativeTileLevel,
             uint64_t relativeTileMortonId,
             bool isAvailable) {
            self.setContentAvailable(
                relativeTileLevel,
                relativeTileMortonId,
                isAvailable);
          },
          py::arg("relative_tile_level"),
          py::arg("relative_tile_morton_id"),
          py::arg("is_available"))
      .def(
          "is_subtree_available",
          py::overload_cast<
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::SubtreeAvailability::isSubtreeAvailable,
              py::const_),
          py::arg("this_subtree_id"),
          py::arg("check_subtree_id"))
      .def(
          "is_subtree_available",
          py::overload_cast<
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::SubtreeAvailability::isSubtreeAvailable,
              py::const_),
          py::arg("this_subtree_id"),
          py::arg("check_subtree_id"))
      .def(
          "is_subtree_available",
          py::overload_cast<uint64_t>(
              &Cesium3DTiles::SubtreeAvailability::isSubtreeAvailable,
              py::const_),
          py::arg("relative_subtree_morton_id"))
      .def(
          "set_subtree_available",
          py::overload_cast<
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeometry::QuadtreeTileID&,
              bool>(
              &Cesium3DTiles::SubtreeAvailability::setSubtreeAvailable),
          py::arg("this_subtree_id"),
          py::arg("set_subtree_id"),
          py::arg("is_available"))
      .def(
          "set_subtree_available",
          py::overload_cast<
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeometry::OctreeTileID&,
              bool>(
              &Cesium3DTiles::SubtreeAvailability::setSubtreeAvailable),
          py::arg("this_subtree_id"),
          py::arg("set_subtree_id"),
          py::arg("is_available"))
      .def(
          "set_subtree_available",
          py::overload_cast<uint64_t, bool>(
              &Cesium3DTiles::SubtreeAvailability::setSubtreeAvailable),
          py::arg("relative_subtree_morton_id"),
          py::arg("is_available"))
      .def(
          "model",
          &Cesium3DTiles::SubtreeAvailability::getModel,
          py::return_value_policy::reference_internal,
          "The glTF 2.1 model (3DTILES_subtree) that holds the subtree.")
      .def(
          "subtree",
          [](const Cesium3DTiles::SubtreeAvailability& self)
              -> std::optional<CesiumTilesetJson::Subtree> {
            // v0.67 keeps the subtree as a glTF model: this is a converted
            // copy, no longer a reference into the availability object
            return std::move(
                Cesium3DTiles::SubtreeInterop::convertToTilesetJsonSubtree(
                    CesiumGltf::Model(self.getModel()))
                    .value);
          },
          "The subtree as a 3D Tiles 1.1 Subtree: a copy converted from "
          "model(), None when the conversion fails.")
      .def(
          "is_tile_available",
          [](const Cesium3DTiles::SubtreeAvailability& self,
             uint32_t relativeTileLevel,
             py::array_t<uint64_t, py::array::c_style> mortonIds) {
            auto ids = mortonIds.unchecked<1>();
            const py::ssize_t n = ids.shape(0);
            py::array_t<bool> result(n);
            bool* out = static_cast<bool*>(result.mutable_data());
            {
              py::gil_scoped_release release;
              for (py::ssize_t i = 0; i < n; ++i) {
                out[i] = self.isTileAvailable(relativeTileLevel, ids(i));
              }
            }
            return result;
          },
          py::arg("relative_tile_level"),
          py::arg("relative_tile_morton_ids"),
          "Batch check tile availability for an array of morton IDs "
          "at the same relative level. Returns np.ndarray[bool].")
      .def(
          "is_content_available",
          [](const Cesium3DTiles::SubtreeAvailability& self,
             uint32_t relativeTileLevel,
             py::array_t<uint64_t, py::array::c_style> mortonIds,
             size_t contentId) {
            requireSingleContent(contentId);
            auto ids = mortonIds.unchecked<1>();
            const py::ssize_t n = ids.shape(0);
            py::array_t<bool> result(n);
            bool* out = static_cast<bool*>(result.mutable_data());
            {
              py::gil_scoped_release release;
              for (py::ssize_t i = 0; i < n; ++i) {
                out[i] = self.isContentAvailable(relativeTileLevel, ids(i));
              }
            }
            return result;
          },
          py::arg("relative_tile_level"),
          py::arg("relative_tile_morton_ids"),
          py::arg("content_id") = 0,
          "Batch check content availability for an array of morton IDs "
          "at the same relative level. Returns np.ndarray[bool].");

  py::class_<Cesium3DTiles::QuadtreeChildren>(m, "QuadtreeChildren")
      .def(
          py::init<const CesiumGeometry::QuadtreeTileID&>(),
          py::arg("tile_id"))
      .def("size", &Cesium3DTiles::QuadtreeChildren::size)
      .def("to_list", [](const Cesium3DTiles::QuadtreeChildren& self) {
        return quadtree_children_to_vector(self);
      });

  py::class_<Cesium3DTiles::OctreeChildren>(m, "OctreeChildren")
      .def(py::init<const CesiumGeometry::OctreeTileID&>(), py::arg("tile_id"))
      .def("size", &Cesium3DTiles::OctreeChildren::size)
      .def("to_list", [](const Cesium3DTiles::OctreeChildren& self) {
        return octree_children_to_vector(self);
      });

  py::class_<Cesium3DTiles::TileTransform>(m, "TileTransform")
      .def_static(
          "transform",
          [](const CesiumTilesetJson::Tile& tile) {
            return CesiumPython::optionalToNumpy(
                Cesium3DTiles::TileTransform::getTransform(tile));
          })
      .def_static(
          "set_transform",
          [](CesiumTilesetJson::Tile& tile, const py::object& values) {
            Cesium3DTiles::TileTransform::setTransform(
                tile,
                toDmat<4>(values));
          });

  py::class_<Cesium3DTiles::TileBoundingVolumes>(
      m,
      "TileBoundingVolumes")
      .def_static(
          "oriented_bounding_box",
          &Cesium3DTiles::TileBoundingVolumes::getOrientedBoundingBox)
      .def_static(
          "set_oriented_bounding_box",
          &Cesium3DTiles::TileBoundingVolumes::setOrientedBoundingBox)
      .def_static(
          "bounding_region",
          &Cesium3DTiles::TileBoundingVolumes::getBoundingRegion,
          py::arg("bounding_volume"),
          py::arg("ellipsoid"))
      .def_static(
          "set_bounding_region",
          &Cesium3DTiles::TileBoundingVolumes::setBoundingRegion)
      .def_static(
          "bounding_sphere",
          &Cesium3DTiles::TileBoundingVolumes::getBoundingSphere)
      .def_static(
          "set_bounding_sphere",
          &Cesium3DTiles::TileBoundingVolumes::setBoundingSphere)
      .def_static(
          "s2_cell_bounding_volume",
          &Cesium3DTiles::TileBoundingVolumes::getS2CellBoundingVolume,
          py::arg("bounding_volume"),
          py::arg("ellipsoid"))
      .def_static(
          "set_s2_cell_bounding_volume",
          &Cesium3DTiles::TileBoundingVolumes::setS2CellBoundingVolume)
      .def_static(
          "bounding_cylinder_region",
          &Cesium3DTiles::TileBoundingVolumes::getBoundingCylinderRegion)
      .def_static(
          "set_bounding_cylinder_region",
          &Cesium3DTiles::TileBoundingVolumes::
              setBoundingCylinderRegion);

  py::class_<Cesium3DTiles::ImplicitTilingUtilities>(
      m,
      "ImplicitTilingUtilities")
      .def_static(
          "resolve_url",
          py::overload_cast<
              const std::string&,
              const std::string&,
              const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::resolveUrl))
      .def_static(
          "resolve_url",
          py::overload_cast<
              const std::string&,
              const std::string&,
              const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::resolveUrl))
      .def_static(
          "compute_level_denominator",
          &Cesium3DTiles::ImplicitTilingUtilities::
              computeLevelDenominator)
      .def_static(
          "compute_morton_index",
          py::overload_cast<const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeMortonIndex))
      .def_static(
          "compute_morton_index",
          py::overload_cast<const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeMortonIndex))
      .def_static(
          "compute_relative_morton_index",
          py::overload_cast<
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeRelativeMortonIndex))
      .def_static(
          "compute_relative_morton_index",
          py::overload_cast<
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeRelativeMortonIndex))
      .def_static(
          "subtree_root_id",
          py::overload_cast<uint32_t, const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::getSubtreeRootID))
      .def_static(
          "subtree_root_id",
          py::overload_cast<uint32_t, const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::getSubtreeRootID))
      .def_static(
          "absolute_tile_id_to_relative",
          py::overload_cast<
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  absoluteTileIDToRelative))
      .def_static(
          "absolute_tile_id_to_relative",
          py::overload_cast<
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  absoluteTileIDToRelative))
      .def_static(
          "parent_id",
          py::overload_cast<const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::getParentID))
      .def_static(
          "parent_id",
          py::overload_cast<const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::getParentID))
      .def_static(
          "children",
          py::overload_cast<const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::getChildren))
      .def_static(
          "children",
          py::overload_cast<const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::getChildren))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumTilesetJson::BoundingVolume&,
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeospatial::Ellipsoid&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"),
          py::arg("ellipsoid"))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumTilesetJson::BoundingVolume&,
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeospatial::Ellipsoid&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"),
          py::arg("ellipsoid"))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumGeospatial::BoundingRegion&,
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeospatial::Ellipsoid&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"),
          py::arg("ellipsoid"))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumGeospatial::BoundingRegion&,
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeospatial::Ellipsoid&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"),
          py::arg("ellipsoid"))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumGeometry::OrientedBoundingBox&,
              const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumGeometry::OrientedBoundingBox&,
              const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumGeospatial::S2CellBoundingVolume&,
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeospatial::Ellipsoid&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"),
          py::arg("ellipsoid"))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumGeospatial::S2CellBoundingVolume&,
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeospatial::Ellipsoid&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"),
          py::arg("ellipsoid"))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumGeometry::BoundingCylinderRegion&,
              const CesiumGeometry::QuadtreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"))
      .def_static(
          "compute_bounding_volume",
          py::overload_cast<
              const CesiumGeometry::BoundingCylinderRegion&,
              const CesiumGeometry::OctreeTileID&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_volume"),
          py::arg("tile_id"))
      .def_static(
          "compute_bounding_region",
          py::overload_cast<
              const CesiumGeospatial::BoundingRegion&,
              const CesiumGeometry::QuadtreeTileID&,
              const CesiumGeospatial::Ellipsoid&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_region"),
          py::arg("tile_id"),
          py::arg("ellipsoid"))
      .def_static(
          "compute_bounding_region",
          py::overload_cast<
              const CesiumGeospatial::BoundingRegion&,
              const CesiumGeometry::OctreeTileID&,
              const CesiumGeospatial::Ellipsoid&>(
              &Cesium3DTiles::ImplicitTilingUtilities::
                  computeBoundingVolume),
          py::arg("root_bounding_region"),
          py::arg("tile_id"),
          py::arg("ellipsoid"))
      .def_static(
          "compute_morton_index",
          [](py::array_t<uint32_t, py::array::c_style> tileIds) {
            auto buf = tileIds.unchecked<2>();
            if (buf.shape(1) != 3) {
              throw py::value_error(
                  "Expected (N,3) array of (level, x, y) for quadtree "
                  "tile IDs.");
            }
            const py::ssize_t n = buf.shape(0);
            py::array_t<uint64_t> result(n);
            uint64_t* out = static_cast<uint64_t*>(result.mutable_data());
            {
              py::gil_scoped_release release;
              for (py::ssize_t i = 0; i < n; ++i) {
                CesiumGeometry::QuadtreeTileID tid(
                    buf(i, 0),
                    buf(i, 1),
                    buf(i, 2));
                out[i] = Cesium3DTiles::ImplicitTilingUtilities::
                    computeMortonIndex(tid);
              }
            }
            return result;
          },
          py::arg("quadtree_tile_ids"),
          "Batch compute morton indices for an (N,3) array of "
          "(level, x, y) quadtree tile IDs. Returns np.ndarray[uint64].");

  // cesium-native v0.67 renamed registerAllTileContentTypes to
  // registerAllConverterTypes; both names are kept in Python.
  m.def(
      "register_all_tile_content_types",
      &CesiumGltfConverters::registerAllConverterTypes);
  m.def(
      "register_all_converter_types",
      &CesiumGltfConverters::registerAllConverterTypes);
}
