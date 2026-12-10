#pragma once

#include <QString>

// The app was called Omachat before it was Omavibe. What it kept under the old
// name (its settings and its conversations) moves to the new one, once.
namespace Migration {
void fromOmachat(const QString &configHome, const QString &dataHome);
}
