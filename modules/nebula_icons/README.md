# Nebula::Icons

Reusable Fluent UI System Icons catalog and Qt rendering helpers.

The module bundles one icon face with 9558 Regular glyphs plus the upstream
name-to-codepoint catalog. It depends only on Qt Core and Qt Gui.

```cpp
#include <nebula/icons/IconCatalog.h>

Nebula::Icons::initialize();

QAction* save = new QAction;
save->setIcon(Nebula::Icons::icon(
    QStringLiteral("ic_fluent_save_20_regular"),
    16,
    QColor(QStringLiteral("#DDE6F2"))));
```

`catalog()` exposes display metadata for icon browsers. `glyph()` and
`glyphForSize()` resolve upstream names. `font()`, `pixmap()`, `icon()` and
`paintGlyph()` provide rendering helpers without depending on Widgets or the
Nebula theme manager.

The module must be initialized after `QGuiApplication` is created. Lookup and
rendering helpers retry lazy font initialization when possible.

## Visual sizes

Fluent icon designs are optical sizes rather than arbitrary scalable symbols.
Use 12, 16, 20, 24, 32, 40, 48 or 64 pixels where possible. `snapPixelSize()`
and `glyphForSize()` select the nearest available design variant.

## Source and licenses

The icon face and catalog are derived from Microsoft Fluent UI System Icons
1.1.328 under the MIT License. The generated lookup and Qt helper are adapted
from Fluent-Qt 1.12.1 under the MIT License. Both notices are installed with
this module.
