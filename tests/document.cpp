#include "document.h"
#include <cstdio>

namespace fs = std::filesystem;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main() {
    auto dir = fs::temp_directory_path() / (L"voblox-test-" + std::to_wstring(GetCurrentProcessId()));
    CHECK(fs::create_directory(dir));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{dir};
    auto file = dir / L"пример.lua";
    auto other = dir / L"other.lua";
    std::ofstream(file, std::ios::binary) << "original\r\n";
    std::ofstream(other, std::ios::binary).write("a\0b", 3);
    Document doc;
    CHECK(!doc.save());
    CHECK(doc.open(file) && !doc.dirty() && doc.text == "original\r\n");
    doc.text = "новый текст";
    CHECK(doc.dirty() && !doc.open(other) && !doc.open(dir / L"missing.lua"));
    CHECK(doc.path == file && doc.text == "новый текст" && doc.matchesDisk());
    CHECK(doc.save() && !doc.dirty() && doc.matchesDisk());
    doc.text = "draft";
    std::ofstream(file) << "external";
    CHECK(!doc.save() && doc.dirty() && doc.text == "draft");
    CHECK(doc.open(file) && doc.text == "external");
    doc.text.clear();
    CHECK(doc.save() && fs::file_size(file) == 0 && doc.open(file));
    CHECK(!Document::valid("\xff"));
    doc.text.assign(Document::limit, 'a');
    CHECK(doc.save());
    doc.text += 'b';
    CHECK(!doc.save() && doc.matchesDisk());
    fs::remove(file);
    doc.text = "draft";
    CHECK(!doc.save() && !fs::exists(file));
}
