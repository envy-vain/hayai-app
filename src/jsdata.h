#pragma once
#include <QByteArray>
#include <QVariant>

// The site embeds its data as JavaScript literals, not JSON. These read them
// without executing anything.
namespace JsData {
// Values of every `type:"data",data:<value>` in the page.
QVariantList pageData(const QByteArray &html);
// First element of every streamed `.resolve(n, () => [<value>])` in the page.
QVariantList streamed(const QByteArray &html);
}
