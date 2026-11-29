#pragma once

#include "DocumentWorkspace.h"

#include <QString>

struct StructuredSourceAnalysis {
    QString preview;
    QString diagnostic;
    bool valid = false;
};

class StructuredSourceFormatter final
{
public:
    static StructuredSourceAnalysis analyze(
        DocumentWorkspace::Type type,
        const QString& source);

private:
    static StructuredSourceAnalysis analyzeJson(
        const QString& source);
    static StructuredSourceAnalysis analyzeXml(
        const QString& source);
};
