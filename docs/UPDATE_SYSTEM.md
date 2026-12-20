# 应用自动更新

Markdown Editor 的更新入口位于左侧导航栏底部，位于主题按钮和设置按钮之间。
应用在启动后延迟检查 GitHub Releases，也可以随时点击更新按钮手动检查。
更新按钮下方的版本历史按钮可以打开“版本管理”，查看并选择任意正式版本。

## 用户流程

1. 启动后最多每 24 小时自动检查一次，不阻塞首帧和编辑。
2. 有新版本时，更新按钮显示强调色圆点。
3. 点击下载按钮即确认安装；程序下载完整的 Windows x64 发布包，并在导航栏显示
   下载进度。
4. 下载完成后校验 GitHub Release 提供的 SHA-256。
5. 校验通过后无需再次确认，程序自动保存文档和会话，再启动独立更新器并退出。
6. 更新器等待主程序退出，解压并逐文件校验发布清单。
7. 替换失败时自动恢复备份；成功后重新启动应用。

升级和回退的待安装状态会持久化到更新缓存目录。更新器启动失败、安装失败或
用户暂停保存时，已经下载并通过校验的版本包会被保留；更新器失败后重新启动旧
版本时，编辑器会恢复待安装状态，点击更新按钮即可重试。

更新按钮在检查、已是最新、发现更新、下载、取消、等待安装和失败状态下都有
对应的图标、无障碍名称和提示文本。

## 版本管理与回退

“版本管理”会读取 GitHub Releases 中最近 50 个正式版本，忽略草稿、预发布、
SDK 包和缺少 Windows x64 应用包的版本。每个版本显示：

- 当前版本、可升级或可回退；
- 安装包大小和发布日期；
- 升级、重新安装或回退操作名称。

选择低于当前版本的正式版本时，会先显示回退确认。回退沿用与升级相同的下载、
SHA-256、隔离更新器和失败回滚流程。用户笔记、Settings、Skills、MCP 配置和
其他用户数据不会删除。

版本回退需要注意：

- 较新版本写入的配置字段可能不被旧版本识别。
- 用户自定义 `app.qss` 会继续保留。
- 旧版本发布包如果早于文件清单机制，更新器会读取其中的 `VERSION`，重新生成
  兼容清单后执行同样的安全替换。
- 早于版本管理功能发布的旧版本自身不会显示版本管理按钮；完成回退后如需重新
  升级，应下载最新版应用包。独立 `nebula_updater.exe` 会保留在安装目录。
- 回退仍是完整程序包切换，不会把用户数据自动回退到旧格式。

## 组件

- `apps/markdown_editor/update/UpdateService`：GitHub Release 查询、严格版本比较、
  资产选择、下载缓存、SHA-256 和更新器启动。
- `apps/nebula_updater`：独立 GUI 子系统程序，在主进程退出后执行更新。运行前会
  连同当前加载的 Qt Core 运行库一起复制到 AppData 更新目录，因此可以替换安装
  目录中的旧更新器，并且不依赖开发环境的 Qt `PATH`。
- `apps/markdown_editor/update/VersionManagerDialog`：正式版本列表和升级、重新
  安装、回退选择界面。
- `scripts/package.ps1`：生成 `.nebula-install.json` 和最终发布 ZIP。

更新器不是 Git submodule，也不要求主程序退出后继续链接主程序的模块。

## 安装安全

- 只使用稳定 GitHub Release，忽略 draft 和 prerelease。
- 只接受 Windows x64 应用包，忽略 SDK 资产。
- Release 资产必须包含合法的 `sha256:` digest。
- 更新器再次校验整个 ZIP，并校验清单中每个文件的路径、大小和 SHA-256。
- 解压前验证 ZIP 条目，不允许绝对路径或 `..` 越界。
- 只管理 `.nebula-install.json` 中声明的文件，不删除安装目录中的其他用户文件。
- 旧版本清单中不再存在的受管文件，仅在内容仍与清单一致时删除。
- 用户修改过的 `app.qss` 会保留，不会被新版本默认主题覆盖。
- 替换前备份被覆盖或删除的文件；任一替换失败时恢复备份。
- 安装目录不可写时，在下载前给出明确错误，不尝试静默提权。

用户笔记、设置、Skills、会话和 MCP 配置位于 AppData 或用户指定目录，不在
安装目录替换范围内。

## 发布约定

每次发布必须：

1. 更新 `VERSION` 和 `docs/RELEASE_NOTES_v<version>.md`。
2. 构建 `nebula_markdown_editor` 和 `nebula_updater`。
3. 运行 `scripts/package.ps1`。
4. 上传生成的 `dist/Nebula-<version>-Windows-x64.zip` 到对应 GitHub Release。
5. 确认 Release 已标记为 latest，且 asset 的 SHA-256 digest 已生成。

打包脚本要求 Markdown Editor 构建目录中存在 OpenSSL 1.1 的
`libssl-1_1-x64.dll` 和 `libcrypto-1_1-x64.dll`。Qt 5.15 的
`windeployqt` 不会自动复制这两个文件；缺失时脚本会直接失败，避免生成一个
无法访问 GitHub API 或下载更新包的发布包。

发布脚本生成的清单格式：

```json
{
  "schema": 1,
  "product": "nebula",
  "version": "1.7.0",
  "platform": "windows-x64",
  "entrypoint": "nebula_markdown_editor.exe",
  "files": [
    {
      "path": "nebula_markdown_editor.exe",
      "size": 123456,
      "sha256": "..."
    }
  ]
}
```

## 验证

```powershell
ctest --test-dir build -C Release -R nebula_update_tests --output-on-failure
ctest --test-dir build -C Release -R nebula_version_manager_tests --output-on-failure
powershell -NoProfile -ExecutionPolicy Bypass `
  -File tests\updater-smoke.ps1 -Configuration Release
powershell -NoProfile -ExecutionPolicy Bypass `
  -File tests\update-ui-smoke.ps1 -Configuration Release
```

单元测试覆盖版本比较、Release 资产选择、缺失校验值、下载校验和损坏包拒绝。
更新器冒烟测试覆盖解压、文件校验、受管文件替换、旧文件删除、用户文件保留、
自定义 `app.qss` 保留和清单更新。UI 冒烟测试使用本地 Release JSON 验证新版本
按钮、状态栏提示和自动检查路径。
