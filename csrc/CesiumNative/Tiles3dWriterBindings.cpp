#include <CesiumTilesetJson/Schema.h>
#include <CesiumTilesetJson/Subtree.h>
#include <CesiumTilesetJson/Tileset.h>
#include <CesiumTilesetJsonWriter/SchemaWriter.h>
#include <CesiumTilesetJsonWriter/SubtreeWriter.h>
#include <CesiumTilesetJsonWriter/TilesetWriter.h>

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

namespace py = pybind11;

void initTiles3dWriterBindings(py::module& m) {
  py::class_<CesiumTilesetJsonWriter::TilesetWriterResult>(m, "TilesetWriterResult")
      .def(py::init<>())
      .def_property_readonly(
          "tileset_bytes",
          [](const CesiumTilesetJsonWriter::TilesetWriterResult& self) {
            return py::bytes(
                reinterpret_cast<const char*>(self.tilesetBytes.data()),
                self.tilesetBytes.size());
          })
      .def_readwrite(
          "errors",
          &CesiumTilesetJsonWriter::TilesetWriterResult::errors)
      .def_readwrite(
          "warnings",
          &CesiumTilesetJsonWriter::TilesetWriterResult::warnings);

  py::class_<CesiumTilesetJsonWriter::TilesetWriterOptions>(
      m,
      "TilesetWriterOptions")
      .def(py::init<>())
      .def_readwrite(
          "pretty_print",
          &CesiumTilesetJsonWriter::TilesetWriterOptions::prettyPrint);

  py::class_<CesiumTilesetJsonWriter::SubtreeWriterResult>(m, "SubtreeWriterResult")
      .def(py::init<>())
      .def_property_readonly(
          "subtree_bytes",
          [](const CesiumTilesetJsonWriter::SubtreeWriterResult& self) {
            return py::bytes(
                reinterpret_cast<const char*>(self.subtreeBytes.data()),
                self.subtreeBytes.size());
          })
      .def_readwrite(
          "errors",
          &CesiumTilesetJsonWriter::SubtreeWriterResult::errors)
      .def_readwrite(
          "warnings",
          &CesiumTilesetJsonWriter::SubtreeWriterResult::warnings);

  py::class_<CesiumTilesetJsonWriter::SubtreeWriterOptions>(
      m,
      "SubtreeWriterOptions")
      .def(py::init<>())
      .def_readwrite(
          "pretty_print",
          &CesiumTilesetJsonWriter::SubtreeWriterOptions::prettyPrint);

  py::class_<CesiumTilesetJsonWriter::SchemaWriterResult>(m, "SchemaWriterResult")
      .def(py::init<>())
      .def_property_readonly(
          "schema_bytes",
          [](const CesiumTilesetJsonWriter::SchemaWriterResult& self) {
            return py::bytes(
                reinterpret_cast<const char*>(self.schemaBytes.data()),
                self.schemaBytes.size());
          })
      .def_readwrite("errors", &CesiumTilesetJsonWriter::SchemaWriterResult::errors)
      .def_readwrite(
          "warnings",
          &CesiumTilesetJsonWriter::SchemaWriterResult::warnings);

  py::class_<CesiumTilesetJsonWriter::SchemaWriterOptions>(m, "SchemaWriterOptions")
      .def(py::init<>())
      .def_readwrite(
          "pretty_print",
          &CesiumTilesetJsonWriter::SchemaWriterOptions::prettyPrint);

  py::class_<CesiumTilesetJsonWriter::TilesetWriter>(m, "TilesetWriter")
      .def(py::init<>())
      .def_property_readonly(
          "extensions",
          py::overload_cast<>(
              &CesiumTilesetJsonWriter::TilesetWriter::getExtensions),
          py::return_value_policy::reference_internal)
      .def(
          "write_tileset",
          &CesiumTilesetJsonWriter::TilesetWriter::writeTileset,
          py::arg("tileset"),
          py::arg("options") = CesiumTilesetJsonWriter::TilesetWriterOptions());

  py::class_<CesiumTilesetJsonWriter::SubtreeWriter>(m, "SubtreeWriter")
      .def(py::init<>())
      .def_property_readonly(
          "extensions",
          py::overload_cast<>(
              &CesiumTilesetJsonWriter::SubtreeWriter::getExtensions),
          py::return_value_policy::reference_internal)
      .def(
          "write_subtree_json",
          &CesiumTilesetJsonWriter::SubtreeWriter::writeSubtreeJson,
          py::arg("subtree"),
          py::arg("options") = CesiumTilesetJsonWriter::SubtreeWriterOptions())
      .def(
          "write_subtree_binary",
          [](const CesiumTilesetJsonWriter::SubtreeWriter& self,
             const CesiumTilesetJson::Subtree& subtree,
             py::bytes bufferData,
             const CesiumTilesetJsonWriter::SubtreeWriterOptions& options) {
            std::string bytes = bufferData;
            std::vector<std::byte> data(bytes.size());
            for (size_t i = 0; i < bytes.size(); ++i) {
              data[i] =
                  static_cast<std::byte>(static_cast<unsigned char>(bytes[i]));
            }
            return self.writeSubtreeBinary(
                subtree,
                std::span<const std::byte>(data.data(), data.size()),
                options);
          },
          py::arg("subtree"),
          py::arg("buffer_data"),
          py::arg("options") = CesiumTilesetJsonWriter::SubtreeWriterOptions());

  py::class_<CesiumTilesetJsonWriter::SchemaWriter>(m, "SchemaWriter")
      .def(py::init<>())
      .def_property_readonly(
          "extensions",
          py::overload_cast<>(
              &CesiumTilesetJsonWriter::SchemaWriter::getExtensions),
          py::return_value_policy::reference_internal)
      .def(
          "write_schema",
          &CesiumTilesetJsonWriter::SchemaWriter::writeSchema,
          py::arg("schema"),
          py::arg("options") = CesiumTilesetJsonWriter::SchemaWriterOptions());

  m.def(
      "write_tileset",
      [](const CesiumTilesetJson::Tileset& tileset,
         const CesiumTilesetJsonWriter::TilesetWriterOptions& options) {
        CesiumTilesetJsonWriter::TilesetWriter writer;
        return writer.writeTileset(tileset, options);
      },
      py::arg("tileset"),
      py::arg("options") = CesiumTilesetJsonWriter::TilesetWriterOptions());

  m.def(
      "write_subtree_json",
      [](const CesiumTilesetJson::Subtree& subtree,
         const CesiumTilesetJsonWriter::SubtreeWriterOptions& options) {
        CesiumTilesetJsonWriter::SubtreeWriter writer;
        return writer.writeSubtreeJson(subtree, options);
      },
      py::arg("subtree"),
      py::arg("options") = CesiumTilesetJsonWriter::SubtreeWriterOptions());

  m.def(
      "write_schema",
      [](const CesiumTilesetJson::Schema& schema,
         const CesiumTilesetJsonWriter::SchemaWriterOptions& options) {
        CesiumTilesetJsonWriter::SchemaWriter writer;
        return writer.writeSchema(schema, options);
      },
      py::arg("schema"),
      py::arg("options") = CesiumTilesetJsonWriter::SchemaWriterOptions());
}
