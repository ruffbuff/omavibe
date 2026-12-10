#pragma once

#include <QObject>
#include <QVariantList>

class QQuickTextDocument;

// What the chat needs to show an agent's Markdown well: fenced code split out
// so it can be drawn as its own block, and spacing for the rest, which Qt's
// Markdown import leaves with none between paragraphs.
class Markdown : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    // The text as an ordered list of {code: bool, text: string, language: string}.
    Q_INVOKABLE QVariantList blocks(const QString &text) const;
    // Paragraph, list and heading spacing and line height for a TextEdit's document.
    Q_INVOKABLE void polish(QQuickTextDocument *document, int pixelSize) const;
};
