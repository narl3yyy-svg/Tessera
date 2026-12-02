// .tsr container (plan §4.6):
//   manifest.json        schema, version, units, app version, member list
//   document/ocaf.xbf    OCAF binary — the source of truth
//   params.json          user parameters, a readable mirror of the OCAF data
//   preview/*.png        thumbnails (written by the GUI; absent from headless saves)
#include "tsr/doc/Document.h"
#include "OcafApp.h"

#include "tsr/core/Zip.h"

#include <nlohmann/json.hpp>

#include <ctime>
#include <sstream>

namespace tsr::doc {

namespace {
constexpr const char* kSchema = "org.tessera.tsr";
constexpr int kSchemaVersion = 1;
constexpr const char* kManifest = "manifest.json";
constexpr const char* kOcaf = "document/ocaf.xbf";
constexpr const char* kParams = "params.json";
constexpr const char* kVersions = "versions/index.json";   // the version history; each version's OCAF in versions/<n>.xbf
} // namespace

void Document::save(const std::filesystem::path& path, bool markSaved) {
  if (doc_->HasOpenCommand()) throw DocumentError("cannot save while a command is in progress");

  nlohmann::json params = nlohmann::json::array();
  for (const auto& p : userParameters())
    params.push_back({{"name", p.name}, {"expression", p.expression}, {"unit", p.unit},
                      {"comment", p.comment}, {"value", p.value}});

  std::vector<zip::Entry> entries;
  entries.push_back({kManifest, ""}); // filled below, kept first
  entries.push_back({kOcaf, ocafBytes()});
  entries.push_back({kParams, nlohmann::json{{"userParameters", params}}.dump(2)});
  if (!versions_.empty()) {
    nlohmann::json index = nlohmann::json::array();
    for (const auto& v : versions_) {
      index.push_back({{"number", v.number}, {"note", v.note}, {"time", v.time}, {"appVersion", v.appVersion}});
      entries.push_back({"versions/" + std::to_string(v.number) + ".xbf", v.ocaf});
    }
    entries.push_back({kVersions, index.dump(2)});
  }

  nlohmann::json members = nlohmann::json::array();
  for (const auto& e : entries) members.push_back(e.name);
  const nlohmann::json manifest = {
      {"schema", kSchema},
      {"schemaVersion", kSchemaVersion},
      {"appVersion", TSR_VERSION_STRING},
      {"units", {{"internalLength", "cm"}, {"internalAngle", "rad"}, {"defaultLength", defaultLengthUnit()}}},
      {"members", members},
  };
  entries[0].data = manifest.dump(2);

  try {
    zip::write(path, entries);
  } catch (const std::exception& e) {
    throw DocumentError("save failed: " + std::string(e.what()));
  }
  if (markSaved) modified_ = false;
}

std::unique_ptr<Document> Document::load(const std::filesystem::path& path) {
  std::vector<zip::Entry> entries;
  try {
    entries = zip::read(path);
  } catch (const std::exception& e) {
    throw DocumentError(path.string() + ": " + e.what());
  }
  auto member = [&](const char* name) -> const std::string& {
    for (const auto& e : entries)
      if (e.name == name) return e.data;
    throw DocumentError(path.string() + ": missing " + name);
  };

  nlohmann::json manifest;
  try {
    manifest = nlohmann::json::parse(member(kManifest));
  } catch (const nlohmann::json::exception& e) {
    throw DocumentError(path.string() + ": bad manifest: " + e.what());
  }
  if (manifest.value("schema", "") != kSchema) throw DocumentError(path.string() + ": not a Tessera document");
  const int version = manifest.value("schemaVersion", 0);
  if (version < 1 || version > kSchemaVersion)
    throw DocumentError(path.string() + ": unsupported schema version " + std::to_string(version));

  auto result = std::unique_ptr<Document>(new Document(FromOcaf{}, readOcaf(member(kOcaf), path.string())));
  // The version history, when it has one.
  for (const auto& e : entries)
    if (e.name == kVersions) {
      try {
        for (const auto& v : nlohmann::json::parse(e.data)) {
          Version ver;
          ver.number = v.value("number", 0);
          ver.note = v.value("note", std::string());
          ver.time = v.value("time", std::string());
          ver.appVersion = v.value("appVersion", std::string());
          ver.ocaf = member(("versions/" + std::to_string(ver.number) + ".xbf").c_str());
          result->versions_.push_back(std::move(ver));
        }
      } catch (const nlohmann::json::exception& ex) {
        throw DocumentError(path.string() + ": bad version history: " + ex.what());
      }
    }
  return result;
}

Handle(TDocStd_Document) Document::readOcaf(const std::string& bytes, const std::string& where) {
  std::istringstream is(bytes, std::ios::binary);
  Handle(TDocStd_Document) doc;
  const PCDM_ReaderStatus st = ocafApplication()->Open(is, doc);
  if (st != PCDM_RS_OK || doc.IsNull())
    throw DocumentError(where + ": OCAF read failed (PCDM_ReaderStatus " + std::to_string(st) + ")");
  return doc;
}

const Document::Version& Document::addVersion(const std::string& note) {
  if (doc_->HasOpenCommand()) throw DocumentError("cannot save a version while a command is in progress");
  Version v;
  v.number = versions_.empty() ? 1 : versions_.back().number + 1;
  v.note = note;
  const std::time_t now = std::time(nullptr);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S", std::localtime(&now));
  v.time = buf;
  v.appVersion = TSR_VERSION_STRING;
  v.ocaf = ocafBytes();
  versions_.push_back(std::move(v));
  modified_ = true;   // the new version is written with the next save
  return versions_.back();
}

std::unique_ptr<Document> Document::fromVersion(int number) const {
  for (const auto& v : versions_)
    if (v.number == number) {
      auto d = std::unique_ptr<Document>(new Document(FromOcaf{}, readOcaf(v.ocaf, "version " + std::to_string(number))));
      d->versions_ = versions_;
      d->modified_ = true;
      return d;
    }
  throw DocumentError("there is no version " + std::to_string(number));
}

} // namespace tsr::doc
