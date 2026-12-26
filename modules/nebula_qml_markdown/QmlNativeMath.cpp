#include "QmlNativeMath.h"

#include <QByteArray>
#include <QFont>
#include <QFontMetricsF>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>
#include <QVector>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace {
constexpr qreal mathFontSize = 22.0;
constexpr const char* inkPlaceholder = "__NEBULA_MATH_INK__";

enum class NodeKind {
    Row,
    Symbol,
    Fraction,
    Sqrt,
    Script,
    Accent,
    Matrix,
    Space
};

struct MathNode {
    NodeKind kind = NodeKind::Row;
    QString text;
    QVector<MathNode> children;
    QVector<QVector<MathNode>> rows;
};

QString commandSymbol(const QString& command)
{
    static const QHash<QString, QString> symbols = {
        {QStringLiteral("alpha"), QStringLiteral("α")},
        {QStringLiteral("beta"), QStringLiteral("β")},
        {QStringLiteral("gamma"), QStringLiteral("γ")},
        {QStringLiteral("delta"), QStringLiteral("δ")},
        {QStringLiteral("epsilon"), QStringLiteral("ϵ")},
        {QStringLiteral("varepsilon"), QStringLiteral("ε")},
        {QStringLiteral("zeta"), QStringLiteral("ζ")},
        {QStringLiteral("eta"), QStringLiteral("η")},
        {QStringLiteral("theta"), QStringLiteral("θ")},
        {QStringLiteral("vartheta"), QStringLiteral("ϑ")},
        {QStringLiteral("iota"), QStringLiteral("ι")},
        {QStringLiteral("kappa"), QStringLiteral("κ")},
        {QStringLiteral("lambda"), QStringLiteral("λ")},
        {QStringLiteral("mu"), QStringLiteral("μ")},
        {QStringLiteral("nu"), QStringLiteral("ν")},
        {QStringLiteral("xi"), QStringLiteral("ξ")},
        {QStringLiteral("pi"), QStringLiteral("π")},
        {QStringLiteral("rho"), QStringLiteral("ρ")},
        {QStringLiteral("sigma"), QStringLiteral("σ")},
        {QStringLiteral("tau"), QStringLiteral("τ")},
        {QStringLiteral("upsilon"), QStringLiteral("υ")},
        {QStringLiteral("phi"), QStringLiteral("ϕ")},
        {QStringLiteral("varphi"), QStringLiteral("φ")},
        {QStringLiteral("chi"), QStringLiteral("χ")},
        {QStringLiteral("psi"), QStringLiteral("ψ")},
        {QStringLiteral("omega"), QStringLiteral("ω")},
        {QStringLiteral("Gamma"), QStringLiteral("Γ")},
        {QStringLiteral("Delta"), QStringLiteral("Δ")},
        {QStringLiteral("Theta"), QStringLiteral("Θ")},
        {QStringLiteral("Lambda"), QStringLiteral("Λ")},
        {QStringLiteral("Xi"), QStringLiteral("Ξ")},
        {QStringLiteral("Pi"), QStringLiteral("Π")},
        {QStringLiteral("Sigma"), QStringLiteral("Σ")},
        {QStringLiteral("Phi"), QStringLiteral("Φ")},
        {QStringLiteral("Psi"), QStringLiteral("Ψ")},
        {QStringLiteral("Omega"), QStringLiteral("Ω")},
        {QStringLiteral("sum"), QStringLiteral("∑")},
        {QStringLiteral("prod"), QStringLiteral("∏")},
        {QStringLiteral("coprod"), QStringLiteral("∐")},
        {QStringLiteral("int"), QStringLiteral("∫")},
        {QStringLiteral("iint"), QStringLiteral("∬")},
        {QStringLiteral("iiint"), QStringLiteral("∭")},
        {QStringLiteral("oint"), QStringLiteral("∮")},
        {QStringLiteral("infty"), QStringLiteral("∞")},
        {QStringLiteral("partial"), QStringLiteral("∂")},
        {QStringLiteral("nabla"), QStringLiteral("∇")},
        {QStringLiteral("cdot"), QStringLiteral("·")},
        {QStringLiteral("times"), QStringLiteral("×")},
        {QStringLiteral("div"), QStringLiteral("÷")},
        {QStringLiteral("pm"), QStringLiteral("±")},
        {QStringLiteral("mp"), QStringLiteral("∓")},
        {QStringLiteral("le"), QStringLiteral("≤")},
        {QStringLiteral("leq"), QStringLiteral("≤")},
        {QStringLiteral("ge"), QStringLiteral("≥")},
        {QStringLiteral("geq"), QStringLiteral("≥")},
        {QStringLiteral("ne"), QStringLiteral("≠")},
        {QStringLiteral("neq"), QStringLiteral("≠")},
        {QStringLiteral("approx"), QStringLiteral("≈")},
        {QStringLiteral("equiv"), QStringLiteral("≡")},
        {QStringLiteral("sim"), QStringLiteral("∼")},
        {QStringLiteral("propto"), QStringLiteral("∝")},
        {QStringLiteral("in"), QStringLiteral("∈")},
        {QStringLiteral("notin"), QStringLiteral("∉")},
        {QStringLiteral("subset"), QStringLiteral("⊂")},
        {QStringLiteral("subseteq"), QStringLiteral("⊆")},
        {QStringLiteral("supset"), QStringLiteral("⊃")},
        {QStringLiteral("supseteq"), QStringLiteral("⊇")},
        {QStringLiteral("cup"), QStringLiteral("∪")},
        {QStringLiteral("cap"), QStringLiteral("∩")},
        {QStringLiteral("forall"), QStringLiteral("∀")},
        {QStringLiteral("exists"), QStringLiteral("∃")},
        {QStringLiteral("to"), QStringLiteral("→")},
        {QStringLiteral("rightarrow"), QStringLiteral("→")},
        {QStringLiteral("leftarrow"), QStringLiteral("←")},
        {QStringLiteral("leftrightarrow"), QStringLiteral("↔")},
        {QStringLiteral("Rightarrow"), QStringLiteral("⇒")},
        {QStringLiteral("Leftarrow"), QStringLiteral("⇐")},
        {QStringLiteral("Leftrightarrow"), QStringLiteral("⇔")},
        {QStringLiteral("mapsto"), QStringLiteral("↦")},
        {QStringLiteral("ldots"), QStringLiteral("…")},
        {QStringLiteral("cdots"), QStringLiteral("⋯")},
        {QStringLiteral("vdots"), QStringLiteral("⋮")},
        {QStringLiteral("ddots"), QStringLiteral("⋱")},
        {QStringLiteral("angle"), QStringLiteral("∠")},
        {QStringLiteral("degree"), QStringLiteral("°")},
        {QStringLiteral("perp"), QStringLiteral("⊥")},
        {QStringLiteral("parallel"), QStringLiteral("∥")},
        {QStringLiteral("langle"), QStringLiteral("⟨")},
        {QStringLiteral("rangle"), QStringLiteral("⟩")},
        {QStringLiteral("lceil"), QStringLiteral("⌈")},
        {QStringLiteral("rceil"), QStringLiteral("⌉")},
        {QStringLiteral("lfloor"), QStringLiteral("⌊")},
        {QStringLiteral("rfloor"), QStringLiteral("⌋")}
    };
    return symbols.value(command);
}

class MathParser
{
public:
    explicit MathParser(const QString& source)
        : m_source(source)
    {
    }

    MathNode parse()
    {
        return parseSequence(QChar());
    }

private:
    void skipSpaces()
    {
        while (m_index < m_source.size()
               && m_source.at(m_index).isSpace()) {
            ++m_index;
        }
    }

    QString readCommand()
    {
        if (m_index >= m_source.size()
            || m_source.at(m_index) != QLatin1Char('\\')) {
            return {};
        }
        ++m_index;
        if (m_index >= m_source.size()) {
            return {};
        }
        if (!m_source.at(m_index).isLetter()) {
            return QString(m_source.at(m_index++));
        }
        const int start = m_index;
        while (m_index < m_source.size()
               && m_source.at(m_index).isLetter()) {
            ++m_index;
        }
        if (m_index < m_source.size()
            && m_source.at(m_index) == QLatin1Char('*')) {
            ++m_index;
        }
        return m_source.mid(start, m_index - start);
    }

    QString readRawGroup()
    {
        skipSpaces();
        if (m_index >= m_source.size()
            || m_source.at(m_index) != QLatin1Char('{')) {
            if (m_index < m_source.size()) {
                return QString(m_source.at(m_index++));
            }
            return {};
        }
        ++m_index;
        const int start = m_index;
        int depth = 1;
        while (m_index < m_source.size() && depth > 0) {
            const QChar value = m_source.at(m_index++);
            if (value == QLatin1Char('{')) {
                ++depth;
            } else if (value == QLatin1Char('}')) {
                --depth;
            }
        }
        return m_source.mid(
            start, qMax(0, m_index - start - 1));
    }

    MathNode parseGroup()
    {
        skipSpaces();
        if (m_index < m_source.size()
            && m_source.at(m_index) == QLatin1Char('{')) {
            ++m_index;
            MathNode node = parseSequence(QLatin1Char('}'));
            if (m_index < m_source.size()
                && m_source.at(m_index) == QLatin1Char('}')) {
                ++m_index;
            }
            return node;
        }
        return parseAtom();
    }

    MathNode parseEnvironment(const QString& environment)
    {
        const QString closing =
            QStringLiteral("\\end{") + environment + QLatin1Char('}');
        const int end = m_source.indexOf(closing, m_index);
        if (end < 0) {
            return {};
        }
        const QString content = m_source.mid(m_index, end - m_index);
        m_index = end + closing.size();

        QStringList rowSources = content.split(
            QRegularExpression(QStringLiteral("\\\\\\\\")));
        if (!rowSources.isEmpty() && rowSources.last().trimmed().isEmpty()) {
            rowSources.removeLast();
        }
        MathNode matrix;
        matrix.kind = NodeKind::Matrix;
        matrix.text = environment;
        for (const QString& rowSource : rowSources) {
            const QStringList cellSources =
                rowSource.split(QLatin1Char('&'));
            QVector<MathNode> row;
            for (const QString& cell : cellSources) {
                row.append(MathParser(cell).parse());
            }
            matrix.rows.append(row);
        }
        return matrix;
    }

    MathNode commandNode(const QString& command)
    {
        if (command == QStringLiteral("frac")
            || command == QStringLiteral("dfrac")
            || command == QStringLiteral("tfrac")
            || command == QStringLiteral("binom")) {
            MathNode fraction;
            fraction.kind = NodeKind::Fraction;
            fraction.text = command == QStringLiteral("binom")
                ? QStringLiteral("binom") : QString();
            fraction.children.append(parseGroup());
            fraction.children.append(parseGroup());
            return fraction;
        }
        if (command == QStringLiteral("sqrt")) {
            MathNode root;
            root.kind = NodeKind::Sqrt;
            skipSpaces();
            MathNode index;
            if (m_index < m_source.size()
                && m_source.at(m_index) == QLatin1Char('[')) {
                ++m_index;
                const int start = m_index;
                int depth = 1;
                while (m_index < m_source.size() && depth > 0) {
                    if (m_source.at(m_index) == QLatin1Char('[')) {
                        ++depth;
                    } else if (m_source.at(m_index) == QLatin1Char(']')) {
                        --depth;
                    }
                    ++m_index;
                }
                index = MathParser(
                    m_source.mid(start, m_index - start - 1)).parse();
            }
            root.children.append(parseGroup());
            if (!index.children.isEmpty()) {
                root.children.append(index);
            }
            return root;
        }
        if (command == QStringLiteral("overline")
            || command == QStringLiteral("bar")
            || command == QStringLiteral("underline")) {
            MathNode accent;
            accent.kind = NodeKind::Accent;
            accent.text = command;
            accent.children.append(parseGroup());
            return accent;
        }
        if (command == QStringLiteral("vec")
            || command == QStringLiteral("hat")
            || command == QStringLiteral("tilde")
            || command == QStringLiteral("dot")
            || command == QStringLiteral("ddot")) {
            MathNode accent;
            accent.kind = NodeKind::Accent;
            accent.text = command;
            accent.children.append(parseGroup());
            return accent;
        }
        if (command == QStringLiteral("text")
            || command == QStringLiteral("textrm")
            || command == QStringLiteral("operatorname")) {
            MathNode text;
            text.kind = NodeKind::Symbol;
            text.text = readRawGroup();
            return text;
        }
        if (command == QStringLiteral("mathrm")
            || command == QStringLiteral("mathbf")
            || command == QStringLiteral("mathit")
            || command == QStringLiteral("mathcal")
            || command == QStringLiteral("mathsf")
            || command == QStringLiteral("mathtt")
            || command == QStringLiteral("displaystyle")
            || command == QStringLiteral("textstyle")) {
            if (command.endsWith(QStringLiteral("style"))) {
                return {};
            }
            return parseGroup();
        }
        if (command == QStringLiteral("mathbb")) {
            const QString raw = readRawGroup();
            static const QHash<QChar, QString> blackboard = {
                {QLatin1Char('R'), QStringLiteral("ℝ")},
                {QLatin1Char('N'), QStringLiteral("ℕ")},
                {QLatin1Char('Z'), QStringLiteral("ℤ")},
                {QLatin1Char('Q'), QStringLiteral("ℚ")},
                {QLatin1Char('C'), QStringLiteral("ℂ")},
                {QLatin1Char('P'), QStringLiteral("ℙ")}
            };
            MathNode symbol;
            symbol.kind = NodeKind::Symbol;
            for (const QChar value : raw) {
                symbol.text += blackboard.value(value, QString(value));
            }
            return symbol;
        }
        if (command == QStringLiteral("begin")) {
            const QString environment = readRawGroup();
            return parseEnvironment(environment);
        }
        if (command == QStringLiteral("left")
            || command == QStringLiteral("right")) {
            skipSpaces();
            QString delimiter;
            if (m_index < m_source.size()
                && m_source.at(m_index) == QLatin1Char('\\')) {
                const QString escaped = readCommand();
                if (escaped == QStringLiteral("{")
                    || escaped == QStringLiteral("}")) {
                    delimiter = escaped;
                } else if (escaped == QStringLiteral("langle")) {
                    delimiter = QStringLiteral("⟨");
                } else if (escaped == QStringLiteral("rangle")) {
                    delimiter = QStringLiteral("⟩");
                } else if (escaped == QStringLiteral("|")) {
                    delimiter = QStringLiteral("‖");
                }
            } else if (m_index < m_source.size()) {
                delimiter = QString(m_source.at(m_index++));
                if (delimiter == QLatin1Char('.')) {
                    delimiter.clear();
                }
            }
            MathNode symbol;
            symbol.kind = NodeKind::Symbol;
            symbol.text = delimiter;
            return symbol;
        }
        if (command == QStringLiteral("quad")
            || command == QStringLiteral("qquad")
            || command == QStringLiteral(",")
            || command == QStringLiteral(";")
            || command == QStringLiteral(":")
            || command == QStringLiteral("!")
            || command == QLatin1Char(' ')) {
            MathNode space;
            space.kind = NodeKind::Space;
            if (command == QStringLiteral("qquad")) {
                space.text = QStringLiteral("2em");
            } else if (command == QStringLiteral("quad")) {
                space.text = QStringLiteral("1em");
            } else if (command == QStringLiteral("!")) {
                space.text = QStringLiteral("-0.16em");
            } else {
                space.text = QStringLiteral("0.22em");
            }
            return space;
        }
        if (command == QStringLiteral("{")
            || command == QStringLiteral("}")
            || command == QStringLiteral("%")
            || command == QStringLiteral("#")
            || command == QStringLiteral("&")
            || command == QStringLiteral("_")) {
            MathNode symbol;
            symbol.kind = NodeKind::Symbol;
            symbol.text = command;
            return symbol;
        }
        if (command == QStringLiteral("\\")) {
            MathNode space;
            space.kind = NodeKind::Space;
            space.text = QStringLiteral("1em");
            return space;
        }
        const QString mapped = commandSymbol(command);
        if (!mapped.isEmpty()) {
            MathNode symbol;
            symbol.kind = NodeKind::Symbol;
            symbol.text = mapped;
            return symbol;
        }
        MathNode fallback;
        fallback.kind = NodeKind::Symbol;
        fallback.text = command;
        return fallback;
    }

    MathNode parseAtom()
    {
        skipSpaces();
        if (m_index >= m_source.size()) {
            return {};
        }
        const QChar value = m_source.at(m_index);
        if (value == QLatin1Char('\\')) {
            return commandNode(readCommand());
        }
        if (value == QLatin1Char('{')) {
            return parseGroup();
        }
        if (value.isSpace() || value == QLatin1Char('~')) {
            ++m_index;
            MathNode space;
            space.kind = NodeKind::Space;
            space.text = QStringLiteral("0.3em");
            return space;
        }
        const int start = m_index++;
        MathNode symbol;
        symbol.kind = NodeKind::Symbol;
        if (value.isLetterOrNumber()) {
            while (m_index < m_source.size()
                   && m_source.at(m_index).isLetterOrNumber()) {
                ++m_index;
            }
        }
        symbol.text = m_source.mid(start, m_index - start);
        return symbol;
    }

    MathNode parseSequence(QChar closing)
    {
        MathNode row;
        row.kind = NodeKind::Row;
        while (m_index < m_source.size()) {
            skipSpaces();
            if (m_index >= m_source.size()) {
                break;
            }
            if (!closing.isNull() && m_source.at(m_index) == closing) {
                break;
            }
            if (m_source.at(m_index) == QLatin1Char('^')
                || m_source.at(m_index) == QLatin1Char('_')) {
                const QChar scriptKind = m_source.at(m_index++);
                MathNode script;
                script.kind = NodeKind::Script;
                script.children.append(
                    row.children.isEmpty()
                        ? MathNode() : row.children.takeLast());
                MathNode empty;
                script.children.append(empty);
                script.children.append(empty);
                const int slot =
                    scriptKind == QLatin1Char('^') ? 1 : 2;
                script.children[slot] = parseGroup();

                if (m_index < m_source.size()
                    && (m_source.at(m_index) == QLatin1Char('^')
                        || m_source.at(m_index) == QLatin1Char('_'))) {
                    const QChar other = m_source.at(m_index++);
                    const int otherSlot =
                        other == QLatin1Char('^') ? 1 : 2;
                    if (otherSlot != slot) {
                        script.children[otherSlot] = parseGroup();
                    }
                }
                row.children.append(script);
                continue;
            }
            if (m_source.at(m_index) == QLatin1Char('}')) {
                break;
            }
            if (m_source.at(m_index) == QLatin1Char('&')) {
                ++m_index;
                continue;
            }
            MathNode atom = parseAtom();
            if (atom.kind != NodeKind::Row
                || !atom.children.isEmpty()) {
                row.children.append(atom);
            }
        }
        return row;
    }

    QString m_source;
    int m_index = 0;
};

QString escapedXml(const QString& value)
{
    return value.toHtmlEscaped();
}

struct MathBox {
    qreal width = 0;
    qreal height = 0;
    qreal depth = 0;
    QString fragment;
};

class MathRenderer
{
public:
    MathRenderer()
    {
        // Qt 5 在 Windows 上读取 Cambria Math 的 MATH 表时会返回异常的
        // 垂直度量。排版计算使用普通 Cambria，SVG 文本仍由字体栈选择
        // 最合适的数学字形。
        m_font.setFamily(QStringLiteral("Cambria"));
        m_font.setPixelSize(qRound(mathFontSize));
        m_font.setStyleHint(QFont::Serif);
    }

    MathBox render(const MathNode& node)
    {
        switch (node.kind) {
        case NodeKind::Row:
            return renderRow(node.children);
        case NodeKind::Symbol:
            return renderSymbol(node.text);
        case NodeKind::Fraction:
            return renderFraction(node);
        case NodeKind::Sqrt:
            return renderRoot(node);
        case NodeKind::Script:
            return renderScript(node);
        case NodeKind::Accent:
            return renderAccent(node);
        case NodeKind::Matrix:
            return renderMatrix(node);
        case NodeKind::Space:
            return renderSpace(node.text);
        }
        return {};
    }

private:
    QString ink() const
    {
        return QString::fromLatin1(inkPlaceholder);
    }

    QString textElement(
        const QString& text, qreal x, qreal y,
        qreal size = mathFontSize,
        bool bold = false) const
    {
        return QStringLiteral(
            "<text x=\"%1\" y=\"%2\" font-family=\"Cambria, "
            "Times New Roman, serif\" font-size=\"%3\" "
            "font-weight=\"%4\" fill=\"%5\" xml:space=\"preserve\">%6</text>")
            .arg(x, 0, 'f', 3)
            .arg(y, 0, 'f', 3)
            .arg(size, 0, 'f', 2)
            .arg(bold ? 700 : 400)
            .arg(ink(), escapedXml(text));
    }

    MathBox renderRow(const QVector<MathNode>& nodes)
    {
        MathBox box;
        for (const MathNode& node : nodes) {
            const MathBox child = render(node);
            box.fragment += QStringLiteral(
                "<g transform=\"translate(%1,0)\">%2</g>")
                .arg(box.width, 0, 'f', 3)
                .arg(child.fragment);
            box.width += child.width;
            box.height = qMax(box.height, child.height);
            box.depth = qMax(box.depth, child.depth);
        }
        return box;
    }

    MathBox renderSymbol(const QString& text)
    {
        MathBox box;
        if (text.isEmpty()) {
            return box;
        }
        const QFontMetricsF metrics(m_font);
        box.width = metrics.horizontalAdvance(text);
        box.height = metrics.ascent();
        box.depth = metrics.descent();
        box.fragment = textElement(text, 0, 0);
        return box;
    }

    MathBox renderSpace(const QString& kind)
    {
        MathBox box;
        qreal factor = 0.22;
        if (kind == QStringLiteral("1em")) {
            factor = 1.0;
        } else if (kind == QStringLiteral("2em")) {
            factor = 2.0;
        } else if (kind == QStringLiteral("0.3em")) {
            factor = 0.3;
        } else if (kind == QStringLiteral("-0.16em")) {
            factor = -0.16;
        }
        box.width = mathFontSize * factor;
        return box;
    }

    MathBox renderFraction(const MathNode& node)
    {
        if (node.children.size() < 2) {
            return {};
        }
        MathBox numerator = render(node.children.at(0));
        MathBox denominator = render(node.children.at(1));
        const qreal padding = 5.0;
        const qreal gap = 3.0;
        const qreal thickness = 1.25;
        MathBox box;
        box.width = qMax(numerator.width, denominator.width)
            + padding * 2.0;
        const qreal numeratorBaseline =
            -gap - thickness / 2.0 - numerator.depth;
        const qreal denominatorBaseline =
            gap + thickness / 2.0 + denominator.height;
        box.height = qMax(
            numerator.height - numeratorBaseline,
            denominatorBaseline + denominator.depth);
        box.depth = qMax(
            1.0, denominatorBaseline + denominator.depth);
        box.fragment = QStringLiteral(
            "<g transform=\"translate(%1,%2)\">%3</g>"
            "<rect x=\"1\" y=\"%4\" width=\"%5\" height=\"%6\" "
            "rx=\"%7\" fill=\"%8\"/>"
            "<g transform=\"translate(%9,%10)\">%11</g>")
            .arg((box.width - numerator.width) / 2.0, 0, 'f', 3)
            .arg(numeratorBaseline, 0, 'f', 3)
            .arg(numerator.fragment)
            .arg(-thickness / 2.0, 0, 'f', 3)
            .arg(box.width - 2.0, 0, 'f', 3)
            .arg(thickness, 0, 'f', 3)
            .arg(qRound(thickness))
            .arg(ink())
            .arg((box.width - denominator.width) / 2.0, 0, 'f', 3)
            .arg(denominatorBaseline, 0, 'f', 3)
            .arg(denominator.fragment);
        if (node.text == QStringLiteral("binom")) {
            box.fragment =
                QStringLiteral("<text x=\"-1\" y=\"%1\" font-size=\"%2\" "
                               "fill=\"%3\">(</text>")
                    .arg(box.height * 0.35, 0, 'f', 3)
                    .arg(mathFontSize + box.height * 0.75, 0, 'f', 2)
                    .arg(ink())
                + box.fragment
                + QStringLiteral("<text x=\"%1\" y=\"%2\" font-size=\"%3\" "
                                 "fill=\"%4\">)</text>")
                    .arg(box.width - 3, 0, 'f', 3)
                    .arg(box.height * 0.35, 0, 'f', 3)
                    .arg(mathFontSize + box.height * 0.75, 0, 'f', 2)
                    .arg(ink());
            box.width += 12;
            box.height += 5;
            box.depth += 2;
        }
        return box;
    }

    MathBox renderRoot(const MathNode& node)
    {
        if (node.children.isEmpty()) {
            return {};
        }
        const MathBox body = render(node.children.first());
        const qreal top = body.height + 4.0;
        const qreal signWidth = 13.0;
        MathBox box;
        box.width = signWidth + body.width + 5.0;
        box.height = qMax(mathFontSize * 0.72, top);
        box.depth = qMax(2.0, body.depth);
        const qreal radicalBottom = body.depth > 0
            ? -body.depth * 0.45 : 1.0;
        box.fragment = QStringLiteral(
            "<path d=\"M0,%1 L3.2,%2 L6.2,%3 L9.2,%4 "
            "L%5,%4 L%5,%6\" fill=\"none\" stroke=\"%7\" "
            "stroke-width=\"1.35\" stroke-linejoin=\"round\"/>"
            "<g transform=\"translate(%8,0)\">%9</g>")
            .arg(-box.height * 0.48, 0, 'f', 3)
            .arg(-box.height * 0.58, 0, 'f', 3)
            .arg(radicalBottom + 1.5, 0, 'f', 3)
            .arg(-top, 0, 'f', 3)
            .arg(box.width, 0, 'f', 3)
            .arg(-top + 1.15, 0, 'f', 3)
            .arg(ink())
            .arg(signWidth, 0, 'f', 3)
            .arg(body.fragment);
        if (node.children.size() > 1) {
            const MathBox index = render(node.children.at(1));
            box.fragment += QStringLiteral(
                "<g transform=\"translate(-2,%1) scale(0.55)\">%2</g>")
                .arg(-box.height * 0.72, 0, 'f', 3)
                .arg(index.fragment);
        }
        return box;
    }

    MathBox renderScript(const MathNode& node)
    {
        if (node.children.size() < 3) {
            return {};
        }
        const MathBox base = render(node.children.at(0));
        const MathBox superscript = render(node.children.at(1));
        const MathBox subscript = render(node.children.at(2));
        const qreal scale = 0.68;
        const qreal superscriptShift = -mathFontSize * 0.46;
        const qreal subscriptShift = mathFontSize * 0.27;
        const qreal scriptWidth = qMax(
            superscript.width, subscript.width) * scale;
        MathBox box;
        box.width = base.width + scriptWidth + 0.8;
        box.height = qMax(
            base.height,
            -superscriptShift + superscript.height * scale);
        box.depth = qMax(
            base.depth,
            subscriptShift + subscript.depth * scale);
        box.fragment = base.fragment;
        if (superscript.width > 0 || superscript.height > 0) {
            box.fragment += QStringLiteral(
                "<g transform=\"translate(%1,%2) scale(%3)\">%4</g>")
                .arg(base.width + 0.5, 0, 'f', 3)
                .arg(superscriptShift / scale, 0, 'f', 3)
                .arg(scale, 0, 'f', 3)
                .arg(superscript.fragment);
        }
        if (subscript.width > 0 || subscript.height > 0) {
            box.fragment += QStringLiteral(
                "<g transform=\"translate(%1,%2) scale(%3)\">%4</g>")
                .arg(base.width + 0.5, 0, 'f', 3)
                .arg(subscriptShift / scale, 0, 'f', 3)
                .arg(scale, 0, 'f', 3)
                .arg(subscript.fragment);
        }
        return box;
    }

    MathBox renderAccent(const MathNode& node)
    {
        if (node.children.isEmpty()) {
            return {};
        }
        const MathBox body = render(node.children.first());
        MathBox box = body;
        const qreal center = body.width / 2.0;
        if (node.text == QStringLiteral("underline")) {
            box.depth = qMax(box.depth, body.depth + 4.0);
            box.fragment += QStringLiteral(
                "<path d=\"M1,%1 L%2,%1\" stroke=\"%3\" "
                "stroke-width=\"1.2\" fill=\"none\"/>")
                .arg(body.depth + 2.5, 0, 'f', 3)
                .arg(body.width - 1, 0, 'f', 3)
                .arg(ink());
            return box;
        }
        box.height = body.height + 6.0;
        const qreal top = -body.height - 3.5;
        if (node.text == QStringLiteral("vec")) {
            box.fragment += QStringLiteral(
                "<path d=\"M%1,%2 L%3,%2 M%4,%5 L%3,%2 L%4,%6\" "
                "stroke=\"%7\" stroke-width=\"1.2\" fill=\"none\" "
                "stroke-linecap=\"round\" stroke-linejoin=\"round\"/>")
                .arg(center - qMin(8.0, body.width * 0.25), 0, 'f', 3)
                .arg(top, 0, 'f', 3)
                .arg(center + qMin(8.0, body.width * 0.25), 0, 'f', 3)
                .arg(center + qMin(5.0, body.width * 0.16), 0, 'f', 3)
                .arg(top - 2.2, 0, 'f', 3)
                .arg(top + 2.2, 0, 'f', 3)
                .arg(ink());
        } else if (node.text == QStringLiteral("hat")) {
            box.fragment += textElement(
                QStringLiteral("^"), center - 3, top + 4, 16);
        } else if (node.text == QStringLiteral("tilde")) {
            box.fragment += textElement(
                QStringLiteral("~"), center - 4, top + 3, 17);
        } else if (node.text == QStringLiteral("dot")
                   || node.text == QStringLiteral("ddot")) {
            box.fragment += QStringLiteral(
                "<circle cx=\"%1\" cy=\"%2\" r=\"1.8\" fill=\"%3\"/>")
                .arg(center, 0, 'f', 3)
                .arg(top + 1.0, 0, 'f', 3)
                .arg(ink());
            if (node.text == QStringLiteral("ddot")) {
                box.fragment += QStringLiteral(
                    "<circle cx=\"%1\" cy=\"%2\" r=\"1.8\" fill=\"%3\"/>")
                    .arg(center + 6.0, 0, 'f', 3)
                    .arg(top + 1.0, 0, 'f', 3)
                    .arg(ink());
            }
        } else {
            box.fragment += QStringLiteral(
                "<path d=\"M1,%1 L%2,%1\" stroke=\"%3\" "
                "stroke-width=\"1.15\" fill=\"none\"/>")
                .arg(-body.height - 2.0, 0, 'f', 3)
                .arg(body.width - 1, 0, 'f', 3)
                .arg(ink());
        }
        return box;
    }

    MathBox renderMatrix(const MathNode& node)
    {
        if (node.rows.isEmpty()) {
            return {};
        }
        int columns = 0;
        QVector<QVector<MathBox>> cells;
        QVector<qreal> columnWidths;
        QVector<qreal> rowHeights;
        QVector<qreal> rowDepths;
        for (const QVector<MathNode>& row : node.rows) {
            columns = qMax(columns, row.size());
            QVector<MathBox> renderedRow;
            qreal rowHeight = 0;
            qreal rowDepth = 0;
            for (const MathNode& cell : row) {
                const MathBox rendered = render(cell);
                renderedRow.append(rendered);
                rowHeight = qMax(rowHeight, rendered.height);
                rowDepth = qMax(rowDepth, rendered.depth);
            }
            cells.append(renderedRow);
            rowHeights.append(rowHeight);
            rowDepths.append(rowDepth);
        }
        columnWidths.fill(0, columns);
        for (int row = 0; row < cells.size(); ++row) {
            for (int column = 0; column < cells.at(row).size(); ++column) {
                columnWidths[column] = qMax(
                    columnWidths.at(column),
                    cells.at(row).at(column).width);
            }
        }
        const qreal columnGap = 10.0;
        const qreal rowGap = 7.0;
        qreal contentWidth = 0;
        for (const qreal width : columnWidths) {
            contentWidth += width;
        }
        contentWidth += qMax(0, columns - 1) * columnGap;
        qreal contentHeight = 0;
        for (int row = 0; row < cells.size(); ++row) {
            contentHeight += rowHeights.at(row)
                + rowDepths.at(row);
            if (row + 1 < cells.size()) {
                contentHeight += rowGap;
            }
        }
        const bool cases = node.text == QStringLiteral("cases");
        qreal fenceWidth = 0;
        if (node.text == QStringLiteral("pmatrix")
            || node.text == QStringLiteral("bmatrix")
            || node.text == QStringLiteral("Bmatrix")
            || node.text == QStringLiteral("vmatrix")
            || node.text == QStringLiteral("Vmatrix")
            || cases) {
            fenceWidth = node.text == QStringLiteral("vmatrix")
                    || node.text == QStringLiteral("Vmatrix")
                ? 16.0 : 22.0;
        }

        MathBox box;
        box.width = contentWidth + fenceWidth;
        box.height = qMax(mathFontSize * 0.9, contentHeight / 2.0);
        box.depth = qMax(mathFontSize * 0.25, contentHeight - box.height);
        const qreal contentTop = -box.height
            + qMax(0.0, (box.height + box.depth - contentHeight) / 2.0);
        qreal rowTop = contentTop;
        for (int row = 0; row < cells.size(); ++row) {
            qreal columnX = fenceWidth;
            const qreal baseline =
                rowTop + rowHeights.at(row);
            for (int column = 0; column < cells.at(row).size(); ++column) {
                const MathBox& cell = cells.at(row).at(column);
                qreal x = columnX;
                if (cases) {
                    if (column == 0) {
                        x += columnWidths.at(column) - cell.width;
                    }
                } else if (node.text == QStringLiteral("aligned")
                           || node.text == QStringLiteral("align")
                           || node.text == QStringLiteral("align*")) {
                    x += column % 2 == 0
                        ? columnWidths.at(column) - cell.width
                        : 0;
                }
                box.fragment += QStringLiteral(
                    "<g transform=\"translate(%1,%2)\">%3</g>")
                    .arg(x, 0, 'f', 3)
                    .arg(baseline, 0, 'f', 3)
                    .arg(cell.fragment);
                columnX += columnWidths.at(column) + columnGap;
            }
            rowTop += rowHeights.at(row)
                + rowDepths.at(row) + rowGap;
        }

        auto bracketPath = [&](const QString& path) {
            box.fragment += path;
        };
        const qreal top = -box.height;
        const qreal bottom = box.depth;
        if (node.text == QStringLiteral("pmatrix")
            || cases) {
            bracketPath(QStringLiteral(
                "<path d=\"M18,%1 Q4,%2 4,0 Q4,%3 18,%4\" "
                "fill=\"none\" stroke=\"%5\" stroke-width=\"1.35\"/>")
                .arg(top, 0, 'f', 3)
                .arg(top * 0.56, 0, 'f', 3)
                .arg(bottom * 0.56, 0, 'f', 3)
                .arg(bottom, 0, 'f', 3)
                .arg(ink()));
        }
        if (node.text == QStringLiteral("pmatrix")) {
            bracketPath(QStringLiteral(
                "<path d=\"M%1,%2 Q%3,%4 %3,0 Q%3,%5 %1,%6\" "
                "fill=\"none\" stroke=\"%7\" stroke-width=\"1.35\"/>")
                .arg(box.width - 18, 0, 'f', 3)
                .arg(top, 0, 'f', 3)
                .arg(box.width - 4, 0, 'f', 3)
                .arg(top * 0.56, 0, 'f', 3)
                .arg(bottom * 0.56, 0, 'f', 3)
                .arg(bottom, 0, 'f', 3)
                .arg(ink()));
        } else if (node.text == QStringLiteral("bmatrix")
                   || node.text == QStringLiteral("Bmatrix")) {
            const qreal right = box.width - 5.0;
            bracketPath(QStringLiteral(
                "<path d=\"M16,%1 L5,%1 L5,%2 L16,%2\" "
                "fill=\"none\" stroke=\"%3\" stroke-width=\"1.25\"/>"
                "<path d=\"M%4,%1 L%5,%1 L%5,%2 L%4,%2\" "
                "fill=\"none\" stroke=\"%3\" stroke-width=\"1.25\"/>")
                .arg(top, 0, 'f', 3)
                .arg(bottom, 0, 'f', 3)
                .arg(ink())
                .arg(right, 0, 'f', 3)
                .arg(box.width - 5.0, 0, 'f', 3));
        } else if (node.text == QStringLiteral("vmatrix")
                   || node.text == QStringLiteral("Vmatrix")) {
            const qreal stroke = node.text == QStringLiteral("Vmatrix")
                ? 2.2 : 1.2;
            bracketPath(QStringLiteral(
                "<path d=\"M7,%1 L7,%2 M%3,%1 L%3,%2\" "
                "stroke=\"%4\" stroke-width=\"%5\" fill=\"none\"/>")
                .arg(top, 0, 'f', 3)
                .arg(bottom, 0, 'f', 3)
                .arg(box.width - 7, 0, 'f', 3)
                .arg(ink())
                .arg(stroke, 0, 'f', 2));
        }
        return box;
    }

    QFont m_font;
};

QString base64Svg(const QString& svg)
{
    return QString::fromLatin1(svg.toUtf8().toBase64());
}
}

QVariantMap QmlNativeMath::render(const QString& source)
{
    const QString trimmed = source.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const MathNode root = MathParser(trimmed).parse();
    const MathBox box = MathRenderer().render(root);
    if (box.width <= 0 || box.fragment.isEmpty()) {
        return {};
    }

    const qreal padding = 8.0;
    const int width = qCeil(box.width + padding * 2.0);
    const int height = qCeil(box.height + box.depth + padding * 2.0);
    const QString content = QStringLiteral(
        "<g transform=\"translate(%1,%2)\">%3</g>")
        .arg(padding, 0, 'f', 3)
        .arg(padding + box.height, 0, 'f', 3)
        .arg(box.fragment);
    const QString svg = QStringLiteral(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%1\" "
        "height=\"%2\" viewBox=\"0 0 %1 %2\">%3</svg>")
        .arg(width)
        .arg(height)
        .arg(content);
    QString light = svg;
    light.replace(
        QString::fromLatin1(inkPlaceholder),
        QStringLiteral("#111827"));
    QString dark = svg;
    dark.replace(
        QString::fromLatin1(inkPlaceholder),
        QStringLiteral("#DCE5F0"));

    QVariantMap result;
    result.insert(QStringLiteral("width"), width);
    result.insert(QStringLiteral("height"), height);
    result.insert(
        QStringLiteral("svgLightBase64"), base64Svg(light));
    result.insert(
        QStringLiteral("svgDarkBase64"), base64Svg(dark));
    return result;
}
