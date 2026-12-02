#pragma once

#include <QString>

struct Conversation;

namespace AiTranscriptBuilder {

QString build(const Conversation& conversation);

} // namespace AiTranscriptBuilder
