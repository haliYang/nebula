# Nebula::PluginHost

Provider 动态插件的发现、元数据读取和按需加载模块。

- 扫描时只读取 `QPluginLoader::metaData()`。
- 选择 Provider 后才加载 DLL/SO。
- 同一插件 ID 只保留一个实例。
- API 版本不匹配的插件会被忽略。
- 活跃插件不执行进程内卸载，防止网络请求回调进入已释放代码。

加载器本身只依赖 Qt Core 与 `Nebula::PluginApi`，不依赖 UI。
