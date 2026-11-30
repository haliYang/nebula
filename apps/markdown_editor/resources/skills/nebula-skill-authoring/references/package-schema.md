# Nebula Skill 包规范参考

## 必需文件

```text
skill-id/
  manifest.json
  SKILL.md
```

## manifest.json

必需字段：

- `schemaVersion`: 当前为 `1`
- `id`: 小写字母、数字、点、下划线和连字符
- `name`
- `version`

常用可选字段：

- `description`
- `publisher`
- `minEditorVersion`
- `permissions`
- `files`
- `editor.actions`
- `references`

## SKILL.md

入口文件应保持聚焦：

- 说明何时使用。
- 给出核心工作流和输出规则。
- 指向需要按需读取的 references。
- 不重复所有参考细节。

## 编辑器动作

```json
{
  "editor": {
    "actions": [
      {
        "id": "review",
        "label": "审阅",
        "scopes": ["selection", "document"],
        "output": "review",
        "write": false
      }
    ]
  }
}
```

`write:true` 的动作只能用于明确的替换输出，并必须经过宿主写回确认。

## 安全限制

- 禁止符号链接。
- 禁止目录外路径。
- 包最多 500 个文件、10 MB。
- 脚本不会自动执行。
- 市场包必须提供 SHA-256。
