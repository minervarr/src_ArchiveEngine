#include "arc/tag.hh"

#include <chrono>
#include <thread>

#include "arc/log.hh"
#include "tag_internal.hh"

// Writes the tags of FLAC and MP3 files without any third-party library. FLAC gets Vorbis comments and a
// PICTURE block (flac_tag.cc); MP3 gets an ID3v2.4 tag (id3_tag.cc). The audio bytes are never re-encoded
// and never changed: when the new metadata fits in the old header area the file is patched in place, and
// otherwise it is rewritten through a temporary file and renamed over the original.

namespace arc {

Result<void> write_tags(const std::string &path, const TagData &tags) {
    using namespace tagimpl;
    uint8_t magic[4] = {0, 0, 0, 0};
    {
        File f;
        if (!f.open(path, "rb")) return tag_error("cannot open audio file for tagging: " + path);
        if (!f.read(magic, 4)) return tag_error("file too short to be an audio file: " + path);
    }
    const bool flac = magic[0] == 'f' && magic[1] == 'L' && magic[2] == 'a' && magic[3] == 'C';
    const bool id3 = magic[0] == 'I' && magic[1] == 'D' && magic[2] == '3';
    const bool mpegSync = magic[0] == 0xFF && (magic[1] & 0xE0) == 0xE0;   // MP3 with no tag yet
    if (!flac && !id3 && !mpegSync) return tag_error("unsupported audio format (FLAC and MP3 only): " + path);

    // A transient failure (the file briefly locked by a scanner or an antivirus) is worth a retry; a bad file is not.
    Result<void> last = Error{};
    for (int attempt = 0; attempt < 3; ++attempt) {
        last = flac ? write_flac(path, tags) : write_id3(path, tags);
        if (last.ok() || last.error().kind != ErrorKind::Io) break;
        if (attempt < 2) {
            ARC_LOGD("tag save failed for %s, retrying (attempt %d)", path.c_str(), attempt + 1);
            std::this_thread::sleep_for(std::chrono::milliseconds(250 * (attempt + 1)));
        }
    }
    if (!last.ok()) ARC_LOGE("%s", last.error().message.c_str());
    return last;
}

}  // namespace arc
