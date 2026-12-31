// Pure text merging, no game or Windows code, so it can be tested outside Skyrim.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace adl {
using ReadFile = std::function<std::optional<std::string>(const std::string& path)>;  // path relative to Data
using Log = std::function<void(const std::string&)>;

struct Result {
    bool ok = false;                  // false: base not understood, use it unchanged
    std::string text;                 // the merged file when ok
    std::vector<std::string> added;   // projects added
    std::vector<std::string> present; // projects the single file already had
    std::vector<std::string> failed;  // projects skipped because of an error
};

// The two single files as one mod or archive ships them. Either may be missing.
struct FullCopy { std::string label; std::optional<std::string> data, sets; };
struct Copies { std::vector<FullCopy> list; FullCopy vanilla; };  // highest priority first; vanilla only to recognise edits

// Second step, after the small files: adds creatures that the merged text lacks and a full copy has.
class CopyMerge {
public:
    CopyMerge(Copies c, std::vector<std::string> smallProjects) : copies(std::move(c)), small(std::move(smallProjects)) {}
    Result data(const std::string& merged, const Log& log);
    Result sets(const std::string& merged, const Log& log);
private:
    struct Origin { std::string project; size_t copy; };
    Copies copies;
    std::vector<std::string> small, inData;
    std::vector<Origin> origins;
};

bool validName(const std::string& project);
std::vector<std::string> parseManifest(const std::string& text, const Log& log);
Result mergeData(const std::string& base, const std::vector<std::string>& projects, const ReadFile& read, const Log& log);
Result mergeSet(const std::string& base, const std::vector<std::string>& projects, const ReadFile& read, const Log& log);

// False (and logged) if the installed set file is not valid, so that no creature ends up in one file only.
bool checkSetBase(const std::string& base, const Log& log);

// Exposed for tests: throw std::runtime_error when the text is malformed.
void checkDataBlock(const std::vector<std::string>& block, bool& hasMotion);
// Names and numbers that point to nothing. Vanilla has some, so these are warnings and never stop a creature.
std::vector<std::string> crossCheck(const std::vector<std::string>& data, const std::vector<std::string>& motion, const std::vector<std::string>& sets);
void checkMotionBlock(const std::vector<std::string>& block);
std::vector<std::string> splitLines(const std::string& text);
}
