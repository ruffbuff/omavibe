#include "markdown.h"

#include <QQuickTextDocument>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>

QVariantList Markdown::blocks(const QString &text) const {
    QVariantList result;
    QStringList lines;
    bool inCode = false;
    QString language;
    auto flush = [&](bool code) {
        // Blank lines around a block are spacing, not content.
        while (!lines.isEmpty() && lines.first().trimmed().isEmpty())
            lines.removeFirst();
        while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
            lines.removeLast();
        if (!lines.isEmpty())
            result.append(QVariantMap{{"code", code}, {"text", lines.join('\n')}, {"language", language}});
        lines.clear();
    };
    for (const QString &line : text.split('\n')) {
        if (line.trimmed().startsWith("```")) {
            flush(inCode);
            inCode = !inCode;
            language = inCode ? line.trimmed().mid(3).trimmed() : QString();
        } else {
            lines << line;
        }
    }
    // A fence still open is code being written: show it as code already.
    flush(inCode);
    return result;
}

void Markdown::polish(QQuickTextDocument *document, int pixelSize) const {
    if (!document || !document->textDocument())
        return;
    QTextDocument *doc = document->textDocument();
    doc->setDocumentMargin(0);
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        QTextBlockFormat format = block.blockFormat();
        const bool heading = format.headingLevel() > 0;
        const QTextList *list = block.textList();
        const QTextBlock next = block.next();
        // Items of one list sit close; the end of a list is spaced like a paragraph.
        const bool insideList = list && next.isValid() && next.textList();
        format.setLineHeight(118, QTextBlockFormat::ProportionalHeight);
        format.setTopMargin(heading && block != doc->begin() ? pixelSize * 0.6 : 0);
        format.setBottomMargin(!next.isValid() ? 0 : heading ? pixelSize * 0.35 : insideList ? pixelSize * 0.3 : pixelSize * 0.8);
        if (format != block.blockFormat())
            QTextCursor(block).setBlockFormat(format);
    }
}
