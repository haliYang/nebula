# ThemePack 主题资源插件

主题包是不需要编译的资源插件。应用启动时扫描主题包目录，把兼容主题加入
现有主题列表；Widget、QML、背景图片和自定义主题派生继续复用原主题系统。

## 目录结构

```text
plugins/themes/ember-noir/
├── theme-pack.json
├── theme.json
├── README.md
└── assets/
    └── ember-glow.svg
```

应用会扫描以下位置：

1. `NEBULA_THEME_PACK_DIR` 指定的目录。
2. `applicationDirPath()/plugins/themes`。
3. `applicationDirPath()/../plugins/themes`，用于开发构建。

`NEBULA_DISABLE_THEME_PACKS=1` 可以禁用所有外部主题包。

## theme-pack.json

```json
{
  "themePackVersion": 1,
  "id": "my-pack",
  "name": "My Theme Pack",
  "version": "1.0.0",
  "themes": [
    {
      "id": "my-theme",
      "name": "My Theme",
      "description": "主题说明",
      "file": "theme.json",
      "mode": "default"
    }
  ]
}
```

`file`、`backgroundImage` 等相对路径都相对于主题包目录。

## 主题文件

`theme.json` 使用现有设计令牌格式：

```json
{
  "design_system": {
    "color": {
      "appBackground": {
        "$type": "color",
        "$value": "#12100E"
      }
    }
  }
}
```

缺失的派生颜色、字体和尺寸会由主题管理器按核心语义令牌补齐。建议主题包至少
提供背景、表面、文字、边框、强调色、用户消息、代码区和错误/成功颜色。

## 背景图片

```json
{
  "id": "my-theme-bg-img",
  "name": "My Theme_bg_img",
  "file": "theme.json",
  "mode": "default",
  "backgroundImage": "assets/background.svg",
  "backgroundImageFit": "cover",
  "backgroundImageOpacity": 52,
  "panelOpacity": 80
}
```

支持 `cover`、`contain` 和 `tile`。主题包中的背景资源不会复制到用户主题
目录，因此卸载主题包后，对应主题也会从下一次启动的列表中消失。

## 与自定义主题的关系

- ThemePack 主题属于只读插件资源，不出现在“删除主题”操作中。
- 用户可以在 ThemePack 主题基础上保存修改，生成独立的自定义主题。
- 自定义主题继续保存在用户应用数据目录，不修改主题包本身。
- 主题包 ID 与内置主题重复时以内置主题为准。

## 示例

项目自带 [Ember Noir](../plugins/themes/ember-noir/)，包含普通主题和背景图
变体，可直接作为第三方主题包模板。

项目还提供两套 IDE 风格主题包：

- [VS Code Theme Pack](../plugins/themes/vscode-pack/)：`VS Code Dark Modern`、
  `VS Code Light Modern` 和 `VS Code Blue`。
- [Visual Studio Theme Pack](../plugins/themes/visual-studio-pack/)：
  `Visual Studio Dark`、`Visual Studio Light` 和 `Visual Studio Blue`。
