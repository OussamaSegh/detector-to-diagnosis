// SPDX-License-Identifier: MIT
// MiniDAQ - the list-mode file format, MDQ-L2 (Chapter 12; CR-0046, Chapter 42).
//
// A list-mode file is a file header followed by blocks of 20-byte records,
// one record per coincidence or tag, in time order. All fields are
// little-endian. The full specification, with the rules for readers and
// writers, is docs/formats/mdq-l2.md; this header is its implementation.
// MDQ-L2 is MDQ-L1 (docs/formats/mdq-l1.md) with the readout node of each
// single in every record: the writer writes MDQ-L2 only, the reader reads
// both, MDQ-L1's nodes as unknown (no_node).
//
// File header (header_bytes long, a multiple of 8):
//
//  offset  size  field
//       0     8  magic           0x4D 0x44 0x51 0x4C 0x0D 0x0A 0x1A 0x0A ("MDQL\r\n\x1a\n")
//       8     2  major           2 (1 for MDQ-L1): a reader rejects any other major version
//      10     2  minor           0: a 1.x reader reads any 1.y file
//      12     4  header_bytes    40 + metadata_bytes rounded up to a multiple of 8
//      16     4  metadata_bytes  length of the UTF-8 JSON metadata
//      20     4  flags           must be 0 in version 1.0
//      24     4  record_bytes    20 (16 for MDQ-L1): any other value for the major is refused
//      28     4  reserved        must be 0
//      32     m  metadata        JSON, then zero bytes up to a multiple of 8
//   32+m'     4  header_crc      CRC-32 of every byte before it
//   36+m'     4  reserved        must be 0
//
// Block (32 + 20 * record_count bytes):
//
//       0     4  magic           "MDQB" (0x4D 0x44 0x51 0x42)
//       4     4  sequence        0 for the first block of every file, +1 per block
//       8     4  record_count    0 .. max_block_records
//      12     4  flags           bit 0: last block of the run; bit 1: last block of this
//                                file, the run continues in the next; others must be 0
//      16     8  base_time_ps    signed; the time of the block's first record
//      24     4  payload_crc     CRC-32 of the records
//      28     4  header_crc      CRC-32 of bytes 0 .. 27
//      32  20*n  records
//
// Record (20 bytes; MDQ-L1's are the first 16):
//
//       0     4  time_offset     ps after base_time_ps (unsigned)
//       4     2  crystal_a       bits 0-14: crystal of the earlier single; bit 15: delayed
//       6     2  crystal_b       crystal of the later single
//       8     4  dt_ps           signed: second.time - first.time
//      12     2  energy_a        1/32 keV, 0 .. 65535 (2047.97 keV)
//      14     2  energy_b
//      16     1  node_a          the readout node of the earlier single; a tag: the node it
//                                concerns; 0xFF: none or unknown
//      17     1  node_b          the readout node of the later single; a tag: 0xFF
//      18     2  reserved        0
//
// A record whose crystal_a is 0x7FFF is a tag: crystal_b is the tag kind,
// dt_ps its value, and both energies are 0. Records are in nondecreasing time
// order within a block. A writer that receives an earlier record closes the
// block, so a time reset (a clock restart) shows as a block whose base time is
// earlier than the last record of the block before it.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "minidaq/core/expected.hpp"
#include "minidaq/core/single.hpp"

namespace minidaq::listmode {

// [snippet:constants]
inline constexpr std::array<std::byte, 8> file_magic{std::byte{'M'}, std::byte{'D'}, std::byte{'Q'},
                                                     std::byte{'L'}, std::byte{0x0D}, std::byte{0x0A},
                                                     std::byte{0x1A}, std::byte{0x0A}};
inline constexpr std::array<std::byte, 4> block_magic{std::byte{'M'}, std::byte{'D'}, std::byte{'Q'},
                                                      std::byte{'B'}};
inline constexpr std::uint16_t version_major = 2;  // MDQ-L2, written
inline constexpr std::uint16_t version_minor = 0;
inline constexpr std::uint16_t l1_major = 1;  // MDQ-L1, still read
inline constexpr std::size_t file_header_fixed_bytes = 32;
inline constexpr std::size_t block_header_bytes = 32;
inline constexpr std::size_t record_bytes = 20;
inline constexpr std::size_t l1_record_bytes = 16;
inline constexpr std::uint8_t no_node = 0xFF;            // a node byte: none, or unknown (MDQ-L1)
inline constexpr std::size_t max_block_records = 65536;  // 1 MiB of records; a reader's sanity limit
inline constexpr std::size_t max_metadata_bytes = 1U << 20;
inline constexpr std::uint32_t block_flag_end_of_run = 0x1;     // the run ends with this block
inline constexpr std::uint32_t block_flag_end_of_file = 0x2;    // the run continues in the next file
inline constexpr std::uint16_t tag_crystal = 0x7FFF;  // crystal_a of a tag record
inline constexpr std::uint16_t delayed_bit = 0x8000;
inline constexpr float energy_lsb_kev = 1.0F / 32.0F;
// [/snippet:constants]

// The record size of a major version: 20 for MDQ-L2, 16 for MDQ-L1, 0 for any other.
[[nodiscard]] constexpr std::size_t record_bytes_of(std::uint16_t major) noexcept {
  return major == version_major ? record_bytes : major == l1_major ? l1_record_bytes : 0;
}

// The size of a block holding n records (of MDQ-L2 unless told otherwise).
[[nodiscard]] constexpr std::size_t block_bytes(std::size_t n,
                                                std::size_t record_size = record_bytes) noexcept {
  return block_header_bytes + n * record_size;
}

// [snippet:tags]
// What a tag marks. Kind 0 is invalid, kinds 1 .. 1023 are reserved for this
// specification, and 1024 .. 65535 are free for site-specific use. A reader
// skips a kind it does not know.
// NOLINTNEXTLINE(performance-enum-size): the kind is a 16-bit field on disk
enum class TagKind : std::uint16_t {
  gate = 1,  // a physiological trigger (ECG R wave, respiratory phase); value: the gate channel
  time_mark = 2,  // a periodic mark from the acquisition clock; value: the mark's index
  node_lost = 3,  // MDQ-L2 (CR-0047): a readout node was lost; time: its last delivered time,
                  // node: the node, value: the loss timeout in microseconds
};

struct Tag {
  std::uint16_t kind = 0;  // a TagKind, or a kind this program does not know
  Picoseconds time{};
  std::int32_t value = 0;
  std::uint8_t node = no_node;  // MDQ-L2: the node the tag concerns
  friend bool operator==(const Tag&, const Tag&) = default;
};
// [/snippet:tags]

enum class FormatError : std::uint8_t {
  too_short,          // fewer bytes than the structure needs
  bad_magic,          // not the expected magic
  bad_version,        // a major version this program does not read
  bad_header_crc,     // the CRC of a header does not match
  bad_field,          // a size, a flag or a reserved field has a value the specification forbids
  bad_payload_crc,    // the block header is intact but its records are not
  truncated,          // the block's records run past the end of the data
  sequence_gap,       // blocks are missing between two intact blocks
};
inline constexpr std::size_t num_format_errors = 8;
[[nodiscard]] std::string_view to_string(FormatError e) noexcept;

// ---------------------------------------------------------------------------
// File header

struct FileHeader {
  std::uint16_t major = version_major;
  std::uint16_t minor = version_minor;
  std::size_t header_bytes = 0;
  std::size_t record_size = record_bytes;  // of its major version
  std::string_view metadata;  // points into the caller's buffer
};

// The header of an MDQ-L2 file for `metadata` (UTF-8 JSON, not checked here). Allocates: called
// once per file. Empty if the metadata is longer than max_metadata_bytes.
[[nodiscard]] std::vector<std::byte> encode_file_header(std::string_view metadata);

// Checks the magic, the version (2, or 1 for MDQ-L1), the sizes, the record size of the version
// and the CRC. Never reads past `data`.
[[nodiscard]] Expected<FileHeader, FormatError> parse_file_header(std::span<const std::byte> data) noexcept;

// ---------------------------------------------------------------------------
// Writing blocks

// [snippet:writer]
// Fills one block in a buffer the caller owns (a buffer from the sink's pool,
// so the records are written once, where the I/O thread will read them).
// append() either writes the record or says why it belongs in the next block;
// finish() writes the header and the two CRCs and returns the block's size.
// A finished writer can be reused for the next block with reset().
class BlockWriter {
 public:
  enum class Append : std::uint8_t {
    ok,          // written
    full,        // the block has max_records records
    time_range,  // the record is more than 2^32 - 1 ps after the block's base time
    time_reset,  // the record is earlier than the previous one
    invalid,     // a crystal id >= 0x7FFF or a time difference outside int32: never encodable
  };

  // Holds at most max_records records (1 .. max_block_records), fewer if the
  // buffer is smaller than block_bytes(max_records).
  BlockWriter(std::span<std::byte> buffer, std::size_t max_records) noexcept;

  // node_a and node_b: the readout nodes of the earlier and the later single (no_node: unknown).
  [[nodiscard]] Append append(const Coincidence& c, std::uint8_t node_a = no_node,
                              std::uint8_t node_b = no_node) noexcept;
  [[nodiscard]] Append append(const Tag& t) noexcept;
  // The sequence number is given here, not at construction: a sink that
  // starts a new file knows only when the block is complete that it is the
  // first of that file.
  [[nodiscard]] std::size_t finish(std::uint32_t sequence, std::uint32_t flags) noexcept;

  // Starts an empty block in the same buffer (the caller has copied or
  // handed off the finished one), or in a new buffer of the same size.
  void reset() noexcept { count_ = 0; }
  void reset(std::span<std::byte> buffer) noexcept {
    buffer_ = buffer;
    count_ = 0;
  }

  [[nodiscard]] std::size_t records() const noexcept { return count_; }
  [[nodiscard]] Picoseconds first_time() const noexcept { return base_; }  // valid if records() > 0
  [[nodiscard]] Picoseconds last_time() const noexcept { return last_; }   // valid if records() > 0
  [[nodiscard]] std::uint64_t energies_clamped() const noexcept { return clamped_; }

 private:
  [[nodiscard]] Append place(Picoseconds time) noexcept;
  std::span<std::byte> buffer_;
  std::size_t max_records_;
  std::size_t count_ = 0;
  Picoseconds base_{};
  Picoseconds last_{};
  std::uint64_t clamped_ = 0;
};
// [/snippet:writer]

// ---------------------------------------------------------------------------
// Reading blocks

struct BlockView {
  std::size_t offset = 0;  // of the block header, from the start of the data
  std::uint32_t sequence = 0;
  std::uint32_t flags = 0;
  Picoseconds base_time{};
  std::span<const std::byte> records;      // record_count * record_size bytes, CRC checked
  std::size_t record_size = record_bytes;  // 20, or 16 in an MDQ-L1 file

  [[nodiscard]] std::size_t record_count() const noexcept { return records.size() / record_size; }
  [[nodiscard]] bool end_of_run() const noexcept { return (flags & block_flag_end_of_run) != 0; }
  [[nodiscard]] bool end_of_file() const noexcept {
    return (flags & (block_flag_end_of_run | block_flag_end_of_file)) != 0;
  }
};

// Parses and checks one block at the start of `data` (header and payload CRC), whose records have
// the size of the file's major version.
[[nodiscard]] Expected<BlockView, FormatError> parse_block(
    std::span<const std::byte> data, std::size_t record_size = record_bytes) noexcept;

// One decoded record.
struct Record {
  bool is_tag = false;
  Coincidence event;  // valid if !is_tag; energies quantized to 1/32 keV
  Tag tag;            // valid if is_tag
  std::uint8_t node_a = no_node;  // the nodes of the event's singles; no_node in MDQ-L1
  std::uint8_t node_b = no_node;
};
[[nodiscard]] Record decode_record(const BlockView& block, std::size_t i) noexcept;

// MDQ-L2 (CR-0046): whether a record's nodes are the nodes that read its crystals, in a topology
// given as the node of each detector block (no_node for a block that no node reads). A tag, and a
// coincidence whose two nodes are both unknown (an MDQ-L1 file, a writer without a topology), are
// consistent; one known node and one unknown is not.
[[nodiscard]] bool nodes_consistent(const Record& r,
                                    std::span<const std::uint8_t> node_of_block) noexcept;

struct ReadIssue {
  std::size_t offset = 0;
  FormatError error = FormatError::too_short;
  friend bool operator==(const ReadIssue&, const ReadIssue&) = default;
};

// [snippet:reader_stats]
struct ReaderStats {
  std::uint64_t blocks = 0;          // intact blocks returned
  std::uint64_t records = 0;         // records in them
  std::uint64_t blocks_lost = 0;     // sequence numbers never seen, plus blocks with a bad payload
  std::uint64_t records_lost = 0;    // records in blocks whose payload CRC failed
  std::uint64_t bytes_skipped = 0;   // bytes that belonged to no intact block
  bool end_of_run = false;           // the last intact block closed the run
  bool end_of_file = false;          // the last intact block closed the file (end of run or of segment)
};
// [/snippet:reader_stats]

// Walks the blocks of a whole file held in memory (read or mapped). A damaged
// block is reported, not fatal: the reader resynchronizes on the next block
// magic whose header CRC is valid, so one bad sector costs the blocks it
// touches and nothing after them.
class Reader {
 public:
  explicit Reader(std::span<const std::byte> file) noexcept;

  // The file header, or why it could not be read. If it failed, next()
  // returns false at once: without the header the record size is unknown.
  [[nodiscard]] const Expected<FileHeader, FormatError>& header() const noexcept { return header_; }

  // The next intact block; false at the end of the data.
  [[nodiscard]] bool next(BlockView& out);

  [[nodiscard]] const std::vector<ReadIssue>& issues() const noexcept { return issues_; }
  [[nodiscard]] const ReaderStats& stats() const noexcept { return stats_; }

 private:
  void resync(std::size_t from);
  std::span<const std::byte> data_;
  Expected<FileHeader, FormatError> header_;
  std::size_t pos_ = 0;
  std::uint32_t next_sequence_ = 0;  // every file starts at 0, so a lost first block is seen too
  std::vector<ReadIssue> issues_;
  ReaderStats stats_;
};

}  // namespace minidaq::listmode
