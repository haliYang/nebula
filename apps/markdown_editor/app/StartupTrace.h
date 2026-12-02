#pragma once

#include <QString>

namespace StartupTrace {

void setEnabled(bool enabled);
bool enabled();
void mark(const QString& phase);

} // namespace StartupTrace
