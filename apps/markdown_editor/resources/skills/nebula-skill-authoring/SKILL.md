# Nebula Skill 创作

帮助用户把重复工作流整理成 Nebula Skill。

## 设计

1. 明确触发场景、输入、输出、失败条件和不应处理的相邻任务。
2. Skill ID 使用小写字母、数字、点和连字符。
3. 只编写能改善决策或防止具体错误的指令，避免通用助手套话。
4. Skill 不授予额外权限，也不执行脚本。
5. 需要文档动作时在 `editor.actions` 中声明：
   - `id`、`label`
   - `scopes`：`selection`、`document`
   - `output`：`review`、`replaceSelection`、`replaceDocument`
   - `write`：是否会修改文档
6. 替换类动作必须要求模型只返回最终 Markdown。

## 目录结构

```text
skill-id/
  manifest.json
  SKILL.md
```

可选静态资源必须放在 Skill 目录内，不得包含符号链接。

## 验证

- 检查清单 JSON、ID、版本和指令非空。
- 验证动作范围与输出权限一致。
- 用匹配请求和相邻的非匹配请求检查触发边界。
- 通过 Skill Runtime 本地导入测试。
- 发布市场包时使用仓库的 `scripts/package-skill.ps1`，记录 SHA-256。

交付时报告 Skill 名称、用途、权限、编辑器动作和仍需人工验证的内容。
