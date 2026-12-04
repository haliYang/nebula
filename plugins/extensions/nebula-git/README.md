# Nebula Git Document History

只读 Git 文档历史插件。它通过宿主 `git.read` 桥接执行固定参数的 Git 命令：

- 当前文件的提交历史。
- 指定提交相对当前文件的差异。
- 当前工作区未提交差异。
- 将指定历史版本另存为新文件。

插件不提供 commit、push、reset、clean 或直接覆盖当前文件的命令。Git 必须
已安装并在 `PATH` 中可用。
