#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace pvz {
// The game languages, in pvz_language order (en, de, es, fr, it, jp).
enum class Language : uint8_t { En, De, Es, Fr, It, Jp };
// One string the port adds, in every game language. The game fonts have
// Latin-1 for the European languages (no curly quotes, ellipsis or
// guillemets) and only the kana and kanji the Japanese game itself uses.
struct Localized {
  std::u16string_view en, de, es, fr, it, jp;
  // The translation, empty when there is none.
  constexpr std::u16string_view In(Language language) const {
    return std::array{en, de, es, fr, it, jp}[size_t(language)];
  }
  // The translation, English when there is none.
  constexpr std::u16string_view operator()(Language language) const {
    const auto text = In(language);
    return text.empty() ? en : text;
  }
};
}
