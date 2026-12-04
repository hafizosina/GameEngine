#include "assets/AssetTracker.hpp"
#include "data/AssetDB.hpp"
#include "utils/Logger.hpp"
#include "platform/FileSystem.hpp"

namespace Zhenzhu {

void AssetTracker::Init(AssetDB* assetDB) {
    m_DB = assetDB;
    RescanStatus();
    LOG_INFO("AssetTracker ready");
}

void AssetTracker::RescanStatus() {
    if (!m_DB) return;

    auto allEntries = m_DB->GetAll();
    for (const auto& entry : allEntries) {
        AssetEntry* mutableEntry = m_DB->GetEntryMutable(entry.id);
        if (!mutableEntry) continue;

        if (!entry.realPath.empty() && FileSystem::Exists(entry.realPath)) {
            mutableEntry->status = AssetStatus::REAL;
        } else if (!entry.placeholderPath.empty() && FileSystem::Exists(entry.placeholderPath)) {
            mutableEntry->status = AssetStatus::PLACEHOLDER;
        } else {
            mutableEntry->status = AssetStatus::MISSING;
        }
    }

    LOG_DEBUG("AssetTracker: rescan complete");
}

std::string AssetTracker::GetFilter(const std::string& id) const {
    if (!m_DB) return "";
    const AssetEntry* entry = m_DB->GetEntry(id);
    return entry ? entry->filter : "";
}

std::string AssetTracker::Resolve(const std::string& id) {
    if (!m_DB) return "";

    const AssetEntry* entry = m_DB->GetEntry(id);
    if (!entry) {
        LOG_ERROR("AssetTracker: unknown id: " + id);
        return "";
    }

    if (entry->status == AssetStatus::REAL) {
        return FileSystem::ResolvePath(entry->realPath);
    }

    if (entry->status == AssetStatus::PLACEHOLDER) {
        // On Android, baked placeholders live in internal storage, not the APK.
        // ResolvePath detects which location has the file and returns the right path.
        return FileSystem::ResolvePath(entry->placeholderPath);
    }

    if (entry->status == AssetStatus::MISSING) {
        LOG_WARN("AssetTracker: MISSING asset: " + id);
        return ""; // ResourceManager handles this
    }

    return "";
}

AssetStatus AssetTracker::GetStatus(const std::string& id) {
    if (!m_DB) return AssetStatus::MISSING;
    const AssetEntry* entry = m_DB->GetEntry(id);
    if (!entry) return AssetStatus::MISSING;
    return entry->status;
}

std::vector<AssetEntry> AssetTracker::GetAllPlaceholders() const {
    std::vector<AssetEntry> result;
    if (!m_DB) return result;

    for (const auto& entry : m_DB->GetAll()) {
        if (entry.status == AssetStatus::PLACEHOLDER) {
            result.push_back(entry);
        }
    }
    return result;
}

std::vector<AssetEntry> AssetTracker::GetAllMissing() const {
    std::vector<AssetEntry> result;
    if (!m_DB) return result;

    for (const auto& entry : m_DB->GetAll()) {
        if (entry.status == AssetStatus::MISSING) {
            result.push_back(entry);
        }
    }
    return result;
}

void AssetTracker::BakeMissing(bool forceAll) {
    if (!m_DB) return;

    std::vector<AssetEntry> toBake;
    if (forceAll) {
        toBake = m_DB->GetAll();
    } else {
        toBake = GetAllMissing();
    }
    
    if (toBake.empty()) return;

    LOG_INFO("AssetTracker: " + std::to_string(toBake.size()) + (forceAll ? " assets — force baking..." : " missing assets — baking..."));

    bool anyBaked = false;
    for (auto& entry : toBake) {
        if (entry.placeholderPath.empty()) continue;

        // On Android, the APK bundle is read-only. Baked placeholders must be written
        // to internal storage. WritablePath returns the same path on Linux.
        std::string outPath = FileSystem::WritablePath(entry.placeholderPath);

        if (entry.type == AssetType::TEXTURE) {
            if (m_TextureBaker) {
                if (m_TextureBaker(entry.id, outPath)) anyBaked = true;
            } else {
                LOG_WARN("AssetTracker: no TextureBaker registered — skipping " + entry.id);
            }
        } else if (entry.type == AssetType::SOUND || entry.type == AssetType::MUSIC) {
            if (m_SoundBaker) {
                if (m_SoundBaker(entry.id, outPath)) anyBaked = true;
            } else {
                LOG_WARN("AssetTracker: no SoundBaker registered — skipping " + entry.id);
            }
        }
    }

    if (anyBaked) {
        LOG_INFO("AssetTracker: baking finished — re-scanning...");
        RescanStatus();
    }
}

void AssetTracker::Report() const {
    if (!m_DB) return;

    auto allEntries = m_DB->GetAll();
    int total = allEntries.size();
    int realCount = 0;
    int phCount = 0;
    int missingCount = 0;

    for (const auto& entry : allEntries) {
        if (entry.status == AssetStatus::REAL) realCount++;
        else if (entry.status == AssetStatus::PLACEHOLDER) phCount++;
        else if (entry.status == AssetStatus::MISSING) missingCount++;
    }

    LOG_INFO("╔══════════════════════════════════════╗");
    LOG_INFO("║       ASSET TRACKER REPORT           ║");
    LOG_INFO("╠══════════════════════════════════════╣");
    LOG_INFO("║  Total        : " + std::to_string(total));
    LOG_INFO("║  ✅ Real       : " + std::to_string(realCount));
    LOG_INFO("║  🟡 Placeholder: " + std::to_string(phCount));
    LOG_INFO("║  ❌ Missing    : " + std::to_string(missingCount));
    LOG_INFO("╠══════════════════════════════════════╣");

    for (const auto& entry : allEntries) {
        std::string icon = "❌";
        if (entry.status == AssetStatus::REAL) icon = "✅";
        else if (entry.status == AssetStatus::PLACEHOLDER) icon = "🟡";
        
        std::string typeName = "DATA";
        if (entry.type == AssetType::TEXTURE) typeName = "TEXTURE";
        else if (entry.type == AssetType::FONT) typeName = "FONT";
        else if (entry.type == AssetType::SOUND) typeName = "SOUND";
        else if (entry.type == AssetType::MUSIC) typeName = "MUSIC";

        LOG_INFO("║  " + icon + " " + entry.id + " (" + typeName + ")");
    }

    LOG_INFO("╚══════════════════════════════════════╝");
}

} // namespace Zhenzhu
