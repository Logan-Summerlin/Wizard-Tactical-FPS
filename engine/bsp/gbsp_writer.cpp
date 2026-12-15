// GbspWriter: lays out the lumps of a .gbsp file and writes it (see gbsp_writer.h).
#include "engine/bsp/gbsp_writer.h"

#include <cstring>

#include "engine/bsp/bsp_vis.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"

namespace grim {

void gbsp_build_visibility(u32 num_clusters, Span<const u8> rows, Array<u8>& out) {
    out.clear();
    const u32 row_bytes = (num_clusters + 7) / 8;
    gbsp::VisHeader vh{num_clusters, row_bytes};
    const usize table = sizeof(gbsp::VisHeader) + static_cast<usize>(num_clusters) * 4u;
    out.reserve(table + static_cast<usize>(num_clusters) * 8u);
    out.resize(table);
    std::memcpy(out.data(), &vh, sizeof(vh));
    for (u32 c = 0; c < num_clusters; ++c) {
        const u32 offset = static_cast<u32>(out.size());
        std::memcpy(out.data() + sizeof(gbsp::VisHeader) + static_cast<usize>(c) * 4u, &offset, 4);
        const usize row_start = static_cast<usize>(c) * row_bytes;
        if (row_start + row_bytes <= rows.size()) {
            vis_compress_row(rows.data() + row_start, row_bytes, out);
        } else {
            // Missing input rows compress as "nothing visible".
            Array<u8> zero(MemTag::Temp);
            zero.resize(row_bytes, 0);
            vis_compress_row(zero.data(), row_bytes, out);
        }
    }
}

GbspWriter::GbspWriter() : visibility_(MemTag::Tools), light_grid_(MemTag::Tools) {}

void GbspWriter::set_source(std::string_view name, u64 checksum) {
    str_copy(name_, sizeof(name_), name);
    checksum_ = checksum;
}

void GbspWriter::set_raw(gbsp::LumpId id, const void* data, usize bytes) {
    if (id >= gbsp::kLumpCount) return;
    lumps_[id].data = data;
    lumps_[id].size = bytes;
}

void GbspWriter::set_visibility_rows(u32 num_clusters, Span<const u8> rows) {
    gbsp_build_visibility(num_clusters, rows, visibility_);
    set_raw(gbsp::kLumpVisibility, visibility_.data(), visibility_.size());
}

void GbspWriter::set_light_grid(const gbsp::LightGridHeader& header, Span<const gbsp::LightGridCell> cells) {
    light_grid_.clear();
    light_grid_.resize(sizeof(header) + cells.size_bytes());
    std::memcpy(light_grid_.data(), &header, sizeof(header));
    if (!cells.empty()) std::memcpy(light_grid_.data() + sizeof(header), cells.data(), cells.size_bytes());
    set_raw(gbsp::kLumpLightGrid, light_grid_.data(), light_grid_.size());
}

Status GbspWriter::write(Array<u8>& out) const {
    gbsp::Header h{};
    h.magic = gbsp::kMagic;
    h.version = gbsp::kVersion;
    h.flags = flags_;
    h.lump_count = gbsp::kLumpCount;
    h.source_checksum = checksum_;
    std::memcpy(h.source_name, name_, sizeof(h.source_name));
    h.source_name[sizeof(h.source_name) - 1] = '\0';

    // Layout pass.
    u64 cursor = align_up(sizeof(gbsp::Header), 16);
    for (u32 i = 0; i < gbsp::kLumpCount; ++i) {
        const u64 size = (i == gbsp::kLumpEntities) ? entities_.size() + 1 : lumps_[i].size;
        cursor = align_up(static_cast<usize>(cursor), 16);
        if (cursor + size > 0xFFFFFFF0ull) {
            return make_error(ErrorCode::LimitExceeded, "gbsp writer: file exceeds 4 GB (lump %u)", i);
        }
        h.lumps[i].offset = static_cast<u32>(cursor);
        h.lumps[i].size = static_cast<u32>(size);
        cursor += size;
    }
    const usize total = align_up(static_cast<usize>(cursor), 16);

    out.clear();
    out.resize(total, 0);
    std::memcpy(out.data(), &h, sizeof(h));
    for (u32 i = 0; i < gbsp::kLumpCount; ++i) {
        u8* dst = out.data() + h.lumps[i].offset;
        if (i == gbsp::kLumpEntities) {
            if (!entities_.empty()) std::memcpy(dst, entities_.data(), entities_.size());
            dst[entities_.size()] = '\0';
        } else if (lumps_[i].size > 0 && lumps_[i].data) {
            std::memcpy(dst, lumps_[i].data, lumps_[i].size);
        }
    }
    return {};
}

}  // namespace grim
