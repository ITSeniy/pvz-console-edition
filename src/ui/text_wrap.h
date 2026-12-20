#pragma once
#include <string_view>

namespace pvz::ui {
// Prefer spaces, then split a long token at a UTF-8 code point boundary.
// A glyph wider than the whole box still consumes one character.
template<class Measure>
std::string_view NextWrappedLine(std::string_view& text, float width, Measure measure) {
  while (text.starts_with(' ')) text.remove_prefix(1);
  const auto line = text.substr(0, text.find_first_of("\r\n"));
  size_t end = line.size();
  if (measure(line) > width) {
    size_t space = 0;
    for (size_t i = 0; i < line.size();) {
      if (line[i] == ' ') space = i;
      const auto start = i++;
      while (i < line.size() && (static_cast<unsigned char>(line[i]) & 0xC0) == 0x80) ++i;
      if (measure(line.substr(0, i)) > width) {
        end = space ? space : (start ? start : i);
        break;
      }
    }
  }
  text.remove_prefix(end);
  while (text.starts_with(' ')) text.remove_prefix(1);
  if (text.starts_with('\r')) text.remove_prefix(1);
  if (text.starts_with('\n')) text.remove_prefix(1);
  return line.substr(0, end);
}
}  // namespace pvz::ui
