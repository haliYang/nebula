# Skill 市场

Markdown 编辑器的“AI 扩展 > Skill 市场”页面读取静态 JSON 索引，并通过
现有 `Nebula::SkillRuntime` 安装 Skill。市场只负责发现和下载，不控制启用
状态，也不会绕过本地的包校验。

市场索引地址可以填写在页面中，也可以通过
`NEBULA_SKILL_MARKET_URL` 环境变量提供。地址会保存到应用设置。

## 市场索引

```json
{
  "schemaVersion": 1,
  "name": "Example Skill Market",
  "skills": [
    {
      "id": "release-note-writer",
      "name": "发布说明撰写",
      "version": "1.0.0",
      "description": "根据变更记录整理发布说明。",
      "publisher": "Example",
      "downloadUrl": "skills/release-note-writer.skill.json",
      "sha256": "64-character-lowercase-sha256",
      "size": 1234,
      "permissions": ["document.read"]
    }
  ]
}
```

`downloadUrl` 可以是相对索引地址的路径。远程市场必须使用 HTTPS；
普通 HTTP 仅允许 localhost，便于本地开发。`sha256` 必填，`size` 可省略，
填写后会额外校验下载长度。

## Skill 包

市场包是可审计的 JSON 文件，不包含可执行代码。所有文件以 Base64 保存：

```json
{
  "schemaVersion": 1,
  "files": {
    "manifest.json": "eyJzY2hlbWFWZXJzaW9uIjoxLC...",
    "SKILL.md": "IyDlj5HluIPor7TmmI4K..."
  }
}
```

安装时会执行以下检查：

- 下载文件不超过 16 MB，解码后总大小不超过 10 MB。
- 文件数为 1 至 500。
- 路径不能是绝对路径，不能包含盘符或 `..` 越界片段。
- 必须包含合法的 `manifest.json` 和 `SKILL.md`。
- 包内 Skill ID 必须与市场条目 ID 一致。
- SHA-256 和可选的文件大小必须与索引一致。

用户安装的 Skill 如果市场版本更高，可以显式选择“更新”。更新会保留 Skill ID
和启用状态；旧版本先移动到用户目录内的临时备份，新文件复制失败时会回滚。
市场不会自动更新，也不会覆盖内置或工作区提供的同 ID Skill。

## 创建市场包

仓库提供打包脚本，会拒绝符号链接并输出可直接填入市场索引的大小和哈希：

```powershell
.\scripts\package-skill.ps1 `
  -SkillDirectory .\skills\release-note-writer `
  -OutputPath .\market\skills\release-note-writer.skill.json
```
