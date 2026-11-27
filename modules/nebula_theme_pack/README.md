# Nebula::ThemePack

ThemePack 数据资源扫描模块，不依赖 Widgets 或 QML。

- 读取 `theme-pack.json`。
- 解析相对主题文件和背景图片。
- 校验文件存在性。
- 返回纯数据结构 `ThemePackTheme`。
- 外部同名主题覆盖先前定义。

宿主可以使用这些令牌构建 QWidget、QML、Web 或 CLI 界面。
