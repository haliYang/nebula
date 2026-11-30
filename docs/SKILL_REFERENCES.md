# Skill References 与资源

`SKILL.md` 是 Skill 的轻量入口。详细语法、检查清单和示例可以放在
`references/`，模板和静态资源放在 `assets/`。Runtime 会索引这些文件，但
不会自动把全部内容拼接到系统提示词中。

## 目录

```text
skill-id/
  manifest.json
  SKILL.md
  references/
    syntax.md
    checklist.md
  assets/
    template.html
  scripts/
    helper.py
```

`scripts/` 当前只作为静态文件保存，不会执行。

## manifest 描述

资源可以通过可选字段提供面向模型的标题和说明：

```json
{
  "references": [
    {
      "path": "references/syntax.md",
      "title": "Markdown 扩展语法",
      "description": "需要完整语法规则时读取。"
    }
  ]
}
```

未声明元数据时，Runtime 会自动扫描文件；Markdown 文件优先使用第一个一级
标题作为资源标题。

## AI 按需读取

启用含参考资源的 Skill 后，AI 会获得只读工具：

```json
{
  "name": "nebula_skill_read",
  "arguments": {
    "skill": "nebula-markdown-authoring",
    "path": "references/syntax.md"
  }
}
```

可用资源清单会写入工具说明，不包含文件正文。模型仅在需要详细规则时读取，
读取结果进入当前工具调用轮次。

文档处理任务不使用工具循环，而是在总字符预算内自动补充选中的 Skill 的
references。该预算目前为 48000 字符。

## 校验

- 文件必须位于 Skill 目录内。
- 拒绝绝对路径、盘符、`..` 越界和符号链接。
- 单次读取最多 64 KB，绝对上限 512 KB。
- 单个 Skill 最多 500 个资源文件、总大小最多 10 MB。
- 二进制资源不会作为文本注入。
- Skill 目录外的文件不会被读取。

## 界面

Skills 详情页会列出资源路径、标题和大小。市场包可以继续通过 `files` 字段
携带 references 和 assets；安装、更新、SHA-256 与回滚流程不变。
