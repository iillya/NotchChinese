#include "../native/translation_dictionary.h"

#include <windows.h>

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <new>

namespace {

void Write(const std::filesystem::path& path, std::string_view value) {
    std::ofstream file(path, std::ios::binary);
    file.write(value.data(), static_cast<std::streamsize>(value.size()));
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    const std::filesystem::path official = argv[1];
    notch_chinese::TranslationDictionary dictionary;
    std::wstring error;
    assert(dictionary.Load(official, error));
    assert(dictionary.Size() >= 20);
    assert(dictionary.Find(L"File") && *dictionary.Find(L"File") == L"文件");
    assert(dictionary.Find(L"Open...") && *dictionary.Find(L"Open...") == L"打开…");
    assert(!dictionary.Find(L"file"));
    std::wstring resolved;
    assert(dictionary.Resolve(L"file", resolved) && resolved == L"文件");
    assert(dictionary.Resolve(L"Resource Inspectr", resolved) && resolved == L"资源检查器");
    assert(dictionary.Resolve(L"Duplicate Composition: <Demo>", resolved) &&
           resolved == L"复制合成：<Demo>");
    assert(dictionary.Resolve(L"GPU: 1.4 ms", resolved) && resolved == L"GPU：1.4 毫秒");
    assert(!dictionary.Resolve(L"GPU: <script> ms", resolved));
    assert(dictionary.Resolve(L"Refine: 30/30, Render Time: 01s", resolved) &&
           resolved == L"细化：30/30，渲染时间：01s");
    assert(!dictionary.Resolve(L"GPU", resolved));
    assert(dictionary.Resolve(L"Duplicate Composition: <Demo>\tCtrl+D", resolved) &&
           resolved == L"复制合成：<Demo>\tCtrl+D");
    assert(dictionary.Resolve(L"Cut Node\tCtrl+X", resolved) && resolved == L"剪切节点\tCtrl+X");
    assert(dictionary.Resolve(L"Copy Node", resolved) && resolved == L"复制节点");
    assert(dictionary.Resolve(L"Duplicate Node", resolved) && resolved == L"创建节点副本");
    for (const std::wstring name : {L"Null", L"自定义节点 01", L"My Node [A]"}) {
        const std::wstring copy = L"Copy Node: <" + name + L">\tCtrl+C";
        const std::wstring duplicate = L"Duplicate Node: <" + name + L">\tCtrl+D";
        assert(dictionary.Resolve(copy, resolved) && resolved == L"复制节点：<" + name + L">\tCtrl+C");
        assert(dictionary.Resolve(duplicate, resolved) && resolved == L"创建节点副本：<" + name + L">\tCtrl+D");
    }
    assert(!dictionary.Resolve(L"Copy Node: <Line\nBreak>", resolved));
    assert(!dictionary.Resolve(L"My Node [A]", resolved));

    const auto root = std::filesystem::temp_directory_path() /
        (L"NotchChineseDictionaryTest-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directories(root);
    const auto duplicate = root / L"duplicate.json";
    const auto invalidUtf8 = root / L"invalid-utf8.json";
    const auto unknownSchema = root / L"schema.json";
    const auto trailing = root / L"trailing.json";
    const auto reload = root / L"reload.json";
    const auto ambiguous = root / L"ambiguous.json";
    Write(duplicate, R"({"schema":"notch-display-translation-v1","translations":{"A":"甲","A":"乙"}})");
    Write(invalidUtf8, std::string("{\"schema\":\"") + static_cast<char>(0xC0) + "\"}");
    Write(unknownSchema, R"({"schema":"other","translations":{"A":"甲"}})");
    Write(trailing, R"({"schema":"notch-display-translation-v1","translations":{"A":"甲"}}x)");
    Write(reload, R"({"schema":"notch-display-translation-v1","translations":{"Resource Inspector":"重载检查器"}})");
    Write(ambiguous, R"({"schema":"notch-display-translation-v1","translations":{"Add":"相加","add":"添加","GPU":"不可替换"}})");
    notch_chinese::TranslationDictionary contextual;
    assert(contextual.Load(ambiguous, error));
    assert(contextual.Resolve(L"Add", resolved) && resolved == L"相加");
    assert(contextual.Resolve(L"add", resolved) && resolved == L"添加");
    assert(!contextual.Resolve(L"ADD", resolved));
    assert(!contextual.Resolve(L"GPU", resolved));
    error.clear();
    assert(dictionary.Load(reload, error));
    assert(dictionary.Resolve(L"Resource Inspectr", resolved) && resolved == L"重载检查器");
    alignas(notch_chinese::TranslationDictionary) unsigned char storage[sizeof(notch_chinese::TranslationDictionary)];
    auto* reused = new(storage) notch_chinese::TranslationDictionary;
    assert(reused->Load(official, error));
    assert(reused->Resolve(L"Resource Inspectr", resolved) && resolved == L"资源检查器");
    reused->~TranslationDictionary();
    reused = new(storage) notch_chinese::TranslationDictionary;
    assert(reused->Load(reload, error));
    assert(reused->Resolve(L"Resource Inspectr", resolved) && resolved == L"重载检查器");
    reused->~TranslationDictionary();
    for (const auto& path : {duplicate, invalidUtf8, unknownSchema, trailing}) {
        notch_chinese::TranslationDictionary rejected;
        error.clear();
        assert(!rejected.Load(path, error));
        assert(!error.empty());
    }
    std::filesystem::remove_all(root);
    std::cout << "PASS: strict dictionary, exact, normalized, fuzzy and placeholder boundaries\n";
    return 0;
}

