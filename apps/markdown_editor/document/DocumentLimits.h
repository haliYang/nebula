#pragma once

namespace DocumentLimits {

constexpr int MediumDocumentCharacters = 250000;
constexpr int AutomaticPreviewCharacters = 1500000;
constexpr int FastPreviewCharacters = 128000;
constexpr int ChunkedLoadCharacters = 500000;
constexpr int SyntaxHighlightCharacters = 250000;
constexpr int InitialLoadChunkCharacters = 65536;
constexpr int LoadChunkCharacters = 131072;
constexpr int LoadFrameBudgetMs = 10;

} // namespace DocumentLimits
