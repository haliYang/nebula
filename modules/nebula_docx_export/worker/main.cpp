#include <pybind11/embed.h>
#include <pybind11/pybind11.h>

#include <Python.h>

#include <fstream>
#include <filesystem>
#include <iterator>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace py = pybind11;

namespace {

struct Options
{
    std::string pythonHome;
    std::string appDir;
    std::string requestPath;
    std::string responsePath;
};

#ifdef _WIN32
std::string utf8(const wchar_t* value)
{
    if (!value || !*value) {
        return {};
    }
    const int size = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, value, -1,
        nullptr, 0, nullptr, nullptr);
    if (size <= 1) {
        return {};
    }
    std::string result(static_cast<std::size_t>(size - 1), '\0');
    WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, value, -1,
        result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring widePath(const std::string& path)
{
    const int size = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, path.data(),
        static_cast<int>(path.size()), nullptr, 0);
    if (size <= 0) {
        return std::wstring();
    }
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, path.data(),
        static_cast<int>(path.size()), wide.data(), size);
    return wide;
}
#else
std::string widePath(const std::string& path)
{
    return path;
}
#endif

std::string jsonEscape(const std::string& value)
{
    std::string result;
    result.reserve(value.size() + 16);
    for (const unsigned char character : value) {
        switch (character) {
        case '"':
            result += "\\\"";
            break;
        case '\\':
            result += "\\\\";
            break;
        case '\n':
            result += "\\n";
            break;
        case '\r':
            result += "\\r";
            break;
        case '\t':
            result += "\\t";
            break;
        default:
            if (character >= 0x20) {
                result += static_cast<char>(character);
            }
            break;
        }
    }
    return result;
}

void writeFailure(
    const std::string& responsePath, const std::string& message)
{
    if (responsePath.empty()) {
        return;
    }
    std::ofstream file(
        std::filesystem::path(widePath(responsePath)),
        std::ios::binary | std::ios::trunc);
    file << "{\"ok\":false,\"message\":\""
         << jsonEscape(message)
         << "\",\"warnings\":[]}";
}

bool parseOptions(
    int argc, wchar_t** argv, Options* options, std::string* error)
{
    auto assign = [&](const std::string& name, int& index) {
        if (index + 1 >= argc) {
            *error = "Missing value for " + name;
            return false;
        }
        const std::string value = utf8(argv[++index]);
        if (name == "--python-home") {
            options->pythonHome = value;
        } else if (name == "--app-dir") {
            options->appDir = value;
        } else if (name == "--request") {
            options->requestPath = value;
        } else if (name == "--response") {
            options->responsePath = value;
        }
        return true;
    };

    for (int index = 1; index < argc; ++index) {
        const std::string argument = utf8(argv[index]);
        if (!assign(argument, index)) {
            return false;
        }
    }
    if (options->pythonHome.empty()
        || options->appDir.empty()
        || options->requestPath.empty()
        || options->responsePath.empty()) {
        *error =
            "Usage: nebula_docx_worker --python-home DIR --app-dir DIR "
            "--request FILE --response FILE";
        return false;
    }
    return true;
}

std::string readTextFile(const std::string& path)
{
    std::ifstream file(
        std::filesystem::path(widePath(path)), std::ios::binary);
    return std::string(
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>());
}

bool configurePython(
    const Options& options, std::string* error)
{
    PyConfig config;
    PyConfig_InitIsolatedConfig(&config);
    config.install_signal_handlers = 0;

    PyStatus status = PyConfig_SetBytesString(
        &config, &config.home, options.pythonHome.c_str());
    if (!PyStatus_Exception(status)) {
        const std::string program =
            options.pythonHome + "/python.exe";
        status = PyConfig_SetBytesString(
            &config, &config.program_name, program.c_str());
    }
    if (!PyStatus_Exception(status)) {
        status = Py_InitializeFromConfig(&config);
    }
    if (PyStatus_Exception(status)) {
        *error = status.err_msg ? status.err_msg
                                : "Python initialization failed";
    }
    PyConfig_Clear(&config);
    return !PyStatus_Exception(status) ? true : false;
}

std::string runConverter(const Options& options)
{
    py::gil_scoped_acquire acquire;
    py::module_ sys = py::module_::import("sys");
    sys.attr("path").attr("insert")(0, py::str(options.appDir));
    const std::string request = readTextFile(options.requestPath);
    if (request.empty()) {
        throw std::runtime_error("The DOCX request file is empty or unreadable");
    }
    py::module_ worker = py::module_::import("nebula_docx.worker");
    return worker.attr("run")(py::str(request), py::str(options.responsePath))
        .cast<std::string>();
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
#ifndef _WIN32
    std::string startupError;
    Options options;
    for (int index = 1; index + 1 < argc; ++index) {
        const std::string name = argv[index];
        if (name.rfind("--", 0) != 0) {
            continue;
        }
        const std::string value = argv[++index];
        if (name == "--python-home") {
            options.pythonHome = value;
        } else if (name == "--app-dir") {
            options.appDir = value;
        } else if (name == "--request") {
            options.requestPath = value;
        } else if (name == "--response") {
            options.responsePath = value;
        }
    }
    if (options.pythonHome.empty() || options.appDir.empty()
        || options.requestPath.empty() || options.responsePath.empty()) {
        startupError = "Invalid worker arguments";
    }
#else
    Options options;
    std::string startupError;
    if (!parseOptions(argc, argv, &options, &startupError)) {
        if (options.responsePath.empty()) {
            return 2;
        }
    }
#endif

    if (startupError.empty()
        && !configurePython(options, &startupError)) {
        writeFailure(options.responsePath, startupError);
        return 1;
    }
    try {
        if (startupError.empty()) {
            runConverter(options);
            return 0;
        }
        writeFailure(options.responsePath, startupError);
        return 2;
    } catch (const py::error_already_set& exception) {
        writeFailure(options.responsePath, exception.what());
        return 1;
    } catch (const std::exception& exception) {
        writeFailure(options.responsePath, exception.what());
        return 1;
    }
}
