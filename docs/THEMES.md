# 设计资源与主题系统

界面现在由 `DesignSystem` 令牌和 QSS 模板共同生成，右侧消息区由 QGraphicsScene 原生绘制。控件和图形项不再包含固定主题色，切换主题时会重新解析全部语义令牌、更新应用调色板、重绘消息 Markdown，并持久化选择。

## 资源结构

```text
modules/nebula_theme_widget/themes/
├── manifest.json          # 主题清单
├── nebula-themes.json     # 多模式语义令牌
├── nebula-vivid-themes.json # 6 套高饱和/科技风格令牌
├── theme.json             # 原始 QDTS Light 令牌，作为兼容主题
└── themes.qrc             # Qt 资源注册

resources/app.qss          # 不含固定颜色的 QSS 模板源文件
```

构建时 `CMakeLists.txt` 会把 `app.qss` 写入生成的
`AppStyleTemplate.h`，再由主题管理器展开令牌。模板不经过多配置
Qt Resource，避免 Release/Debug 使用不同步的 `qrc_resources.cpp`
缓存，确保主题切换时 QWidget 外壳和 QGraphicsView 消息区使用同一版样式。

## 运行时外部模板

程序启动和每次切换主题时按以下顺序选择 QSS 模板：

1. 优先读取 `QCoreApplication::applicationDirPath()/app.qss`。
2. 外部文件不存在、为空、超过 2MB 或无法读取时，回退到编译进 EXE 的 `AppStyleTemplate::value`。
3. 使用当前主题的 `DesignSystem::resolveTemplate()` 展开 `{color.*}`、`{dimension.*}` 和 `{typography.*}`。
4. 将展开结果应用到 QApplication。

主题管理器通过 `QFileSystemWatcher` 监听 EXE 目录和外部 `app.qss`。
保存文件后的 120ms 防抖窗口结束后会自动重新加载，不需要重启或重新编译。
编辑器如果采用“删除后重建”的原子保存方式，目录监听仍能重新建立文件监听。

打包脚本会在发布目录复制一份可编辑的 `app.qss`。删除该文件即可立即验证
内置模板回退路径。外部模板仍需遵守当前主题的令牌名称；未知令牌不会被
静默替换为任意颜色，建议先复制内置模板再修改。

主题 JSON 沿用项目已有的 Tokens Studio 风格：

```json
{
    "design_system": {
        "color": {
            "appAccent": {
                "$type": "color",
                "$value": "#84B4FF",
                "$value-light": "#3276E8"
            }
        },
        "dimension": {
            "radiusCard": {
                "$type": "dimension",
                "$value": "13px"
            }
        }
    }
}
```

QSS 模板通过完整令牌路径取值：

```css
QPushButton#sendButton {
    background-color: {color.appAccent};
    color: {color.appAccentText};
    border-radius: {dimension.radiusSmall};
}
```

## 语义令牌

应用层主要使用以下稳定契约，主题只需提供这些值即可：

| 分类 | 令牌 |
| --- | --- |
| 页面 | `appBackground`、`appSidebar`、`appSurface`、`appSurfaceRaised` |
| 文本 | `appText`、`appTextMuted`、`appTextFaint`、`appDisabledText` |
| 强调色 | `appAccent`、`appAccentHover`、`appAccentPressed`、`appAccentText` |
| 对话 | `appUserSurface`、`appUserBorder`、`appSelection` |
| 状态 | `appSuccess`、`appSuccessSurface`、`appError`、`appErrorSurface` |
| 其他 | `appBorder`、`appCodeSurface`、`appCodeText`、`appScrollbar` |

尺寸使用 `dimension.*`，字体使用 `typography.family*` 与 `typography.size*`。
其中 `typography.sizeCode` 专门控制 Markdown 围栏代码和高亮文本，避免为了
放大代码而连带放大所有辅助标签。

## 内置主题

| ID | 名称 | 来源 |
| --- | --- | --- |
| `nebula-dark` | Nebula Dark | `nebula-themes.json` 的 `default` 模式 |
| `nebula-light` | Nebula Light | `nebula-themes.json` 的 `light` 模式 |
| `nebula-forest` | Forest | `nebula-themes.json` 的 `forest` 模式 |
| `nebula-ocean` | Deep Ocean | `nebula-themes.json` 的 `ocean` 模式 |
| `neon-circuit` | Neon Circuit | `nebula-vivid-themes.json` 的 `default` 模式 |
| `synthwave` | Synthwave | `nebula-vivid-themes.json` 的 `synthwave` 模式 |
| `aurora-lab` | Aurora Lab | `nebula-vivid-themes.json` 的 `aurora` 模式 |
| `solar-flare` | Solar Flare | `nebula-vivid-themes.json` 的 `solar` 模式 |
| `matrix-terminal` | Matrix Terminal | `nebula-vivid-themes.json` 的 `matrix` 模式 |
| `sakura-pulse` | Sakura Pulse | `nebula-vivid-themes.json` 的 `sakura` 模式 |
| `qdts-light` | QDTS Light | 原始 `theme.json` |
| `nebula-dark-bg-img` | Nebula Dark_bg_img | Nebula Dark + 深空星云背景 |
| `nebula-light-bg-img` | Nebula Light_bg_img | Nebula Light + 蓝白光带背景 |
| `nebula-forest-bg-img` | Forest_bg_img | Forest + 雾林等高线背景 |
| `nebula-ocean-bg-img` | Deep Ocean_bg_img | Deep Ocean + 深海波纹背景 |
| `neon-circuit-bg-img` | Neon Circuit_bg_img | Neon Circuit + 电路轨迹背景 |
| `synthwave-bg-img` | Synthwave_bg_img | Synthwave + 合成波落日网格 |
| `aurora-lab-bg-img` | Aurora Lab_bg_img | Aurora Lab + 极光雷达环 |
| `matrix-terminal-bg-img` | Matrix Terminal_bg_img | Matrix Terminal + 代码雨 |

![暗色主题](theme-dark.png)

![亮色主题](theme-light.png)

![Neon Circuit](theme-neon-circuit.png)

![Synthwave](theme-synthwave.png)

![Aurora Lab](theme-aurora-lab.png)

![Solar Flare](theme-solar-flare.png)

![Matrix Terminal](theme-matrix-terminal.png)

![Sakura Pulse](theme-sakura-pulse.png)

### 背景图片主题

`_bg_img` 主题复用对应基础主题的全部令牌，只在 manifest 中附加背景图片、
缩放方式、模糊半径和遮罩参数。背景为项目内的 SVG 图片资源，不依赖网络。
主题编辑器的“编辑区/预览区不透明度”控制内容面板的遮罩强度，“背景模糊”
控制底层图片的模糊程度；内置背景图主题默认使用 90% 面板不透明度和 16px
背景模糊。

![Nebula Dark_bg_img](theme-nebula-dark-bg-img.png)

![Nebula Light_bg_img](theme-nebula-light-bg-img.png)

![Forest_bg_img](theme-nebula-forest-bg-img.png)

![Deep Ocean_bg_img](theme-ocean-bg-img.png)

![Neon Circuit_bg_img](theme-neon-circuit-bg-img.png)

![Synthwave_bg_img](theme-synthwave-bg-img.png)

![Aurora Lab_bg_img](theme-aurora-lab-bg-img.png)

![Matrix Terminal_bg_img](theme-matrix-terminal-bg-img.png)

## Codex 风格设置窗口

设置窗口使用左侧分类导航和右侧独立页面：

1. 连接与模型。
2. 对话行为。
3. Markdown 渲染。
4. 外观与背景。

![设置窗口连接页](settings-connection.png)

“外观与背景”页提供以下可保存配置：

- 应用背景、侧栏、消息表面、用户消息、代码区、正文、强调、成功和错误颜色。
- 界面字体、等宽字体、正文字号、代码字号和标题字号。
- 控件圆角、卡片圆角和胶囊圆角。
- 全局背景图片、覆盖/完整显示/平铺模式、图片强度和面板不透明度。

![设置窗口外观页](settings-appearance.png)

外观页底部提供三个独立操作：

- `保存修改`：更新当前自定义主题；当前是内置主题时会创建自定义副本。
- `新增主题`：基于当前设置创建新的独立自定义主题。
- `删除主题`：删除当前自定义主题并自动回退到内置主题。

![主题保存、新增和删除操作](settings-theme-actions.png)

## 自定义主题与背景图片

保存自定义主题时会把当前主题中已经解析出的全部令牌展开成一份独立 JSON，
再覆盖设置页中修改的值。文件写入
`QStandardPaths::AppDataLocation/themes/`，随后自动加入主题选择列表。
更新主题沿用原 id 和 JSON 文件，新增主题使用新的 UUID；删除主题会同时
清理它复制到 `themes/assets/` 的背景图片。

背景图片不会只记录原始路径，而是复制到同一目录下的 `themes/assets/`。
这样即使移动或删除用户最初选择的图片，自定义主题仍然可用。图片位于应用
最底层的 `BackgroundWidget`；标题栏、侧栏、输入区和消息视图使用半透明
主题表面，消息卡继续保持实体背景以保障文字与代码可读性。

![全局背景图片主题](theme-background-image.png)

## 兼容逻辑

原始 `theme.json` 使用不同命名，例如 `color.centralWidget_background`、`color.text_primary_color`。主题管理器会在加载时执行以下步骤：

1. 用现有 `DesignSystem` 解析 JSON 和 `$value-*` 模式。
2. 为当前模式补齐只定义了默认值的尺寸、字体和资源令牌。
3. 将旧主题的颜色映射到统一语义令牌。
4. 对缺失的消息卡、代码块和错误状态颜色进行确定性的混合推导。
5. 用 `DesignSystem::resolveTemplate()` 展开 QSS 模板。
6. 将展开后的 QSS 同时应用到应用调色板、QWidget 外壳和 QGraphicsView。

## 切换动画

主题下拉框切换时会调用 `ThemeTransition::startTransition()`：

1. 捕获切换前的窗口画面。
2. 立即显示旧画面覆盖层，以主题下拉框为中心启动圆形揭示。
3. 在下一帧应用主题令牌、调色板和全局 QSS，圆形区域逐渐露出新主题。
4. 淡出完成后释放覆盖层并恢复主题下拉框。

`ThemeTransition` 使用旧画面快照，不再同步抓取第二次完整窗口画面。主题管理器也不再遍历全部 Widget 逐个 polish，样式由 QApplication 增量重绘，从而减少点击后的可感知延迟。

因此新主题既可以实现完整的 Nebula 语义契约，也可以只提供基础品牌色，由管理器生成完整的可用界面。

## 添加主题

1. 在 `modules/nebula_theme_widget/themes/` 中新增 JSON，或为现有令牌文件增加 `$value-<mode>`。
2. 在 `manifest.json` 增加主题 ID、显示名、文件和模式。
3. 若新增的是文件，把它加入 `themes.qrc`。
4. 重新构建。启动后可从侧栏“界面主题”切换。

主题文件可以只提供完整的 `color` 令牌，字体和尺寸会由
`DesignThemeManager::ensureSemanticTokens()` 在当前 mode 下补齐。若需要
更具辨识度的外观，也可以为 `dimension.radiusSmall`、`radiusCard` 和
`radiusPill` 提供 mode 专属值，例如 Neon Circuit 使用硬朗小圆角，
Synthwave 和 Sakura Pulse 使用更圆润的卡片。

也可以通过环境变量或参数临时预览：

```powershell
$env:NEBULA_THEME = "nebula-light"
.\build\Release\nebula.exe

.\build\Release\nebula.exe --theme nebula-forest
```

主题选择保存在 `QSettings` 的 `appearance/theme` 中。`NEBULA_THEME` 只覆盖当前进程，不会覆盖已保存设置。

