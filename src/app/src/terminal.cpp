// PongoCAD.com: what "PongoCAD" typed in a terminal of Windows starts. A program with windows, as PongoCAD.exe is, has
// no way to write there, and the terminal does not wait for it. This one lends it its own output and waits.

// It uses only Windows itself, so it needs no library beside it.

#include <windows.h>

#include <array>
#include <cstddef>
#include <cwchar>

namespace {

/// All that was typed after the name of the program, as it was.
const wchar_t* argumentsIn(const wchar_t* line) {
    bool quoted = false;
    while (*line != L'\0' && (quoted || (*line != L' ' && *line != L'\t'))) {
        quoted = quoted != (*line == L'"');
        ++line;
    }
    return line;
}

using Text = std::array<wchar_t, 32'768>; ///< the most Windows takes as a command

/// PongoCAD.exe beside this PongoCAD.com.
bool findProgram(Text& path) {
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length < 4 || length >= path.size()) {
        return false;
    }
    std::wmemcpy(path.data() + length - 4, L".exe", 4);
    return true;
}

bool append(Text& line, const wchar_t* text) {
    const std::size_t from = std::wcslen(line.data());
    const std::size_t length = std::wcslen(text);
    if (from + length >= line.size()) {
        return false;
    }
    std::wmemcpy(line.data() + from, text, length + 1);
    return true;
}

Text program{}; // too large for the stack
Text line{};

} // namespace

int main() {
    const wchar_t* arguments = argumentsIn(GetCommandLineW());
    if (!findProgram(program) || !append(line, L"\"") || !append(line, program.data()) || !append(line, L"\"") || !append(line, arguments)) {
        return 1;
    }
    const bool waits = std::wcsstr(arguments, L" -") != nullptr; // a window of a drawing needs no terminal

    STARTUPINFOW start{};
    start.cb = sizeof(start);
    start.dwFlags = STARTF_USESTDHANDLES;
    start.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    start.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    start.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    const UINT letters = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);

    // Ctrl+C in the terminal ends both.
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    PROCESS_INFORMATION started{};
    DWORD code = 1;
    if (CreateProcessW(program.data(), line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &start, &started) != 0) {
        if (waits) {
            AssignProcessToJobObject(job, started.hProcess);
        }
        ResumeThread(started.hThread);
        code = 0;
        if (waits) {
            WaitForSingleObject(started.hProcess, INFINITE);
            GetExitCodeProcess(started.hProcess, &code);
        }
        CloseHandle(started.hThread);
        CloseHandle(started.hProcess);
    }
    SetConsoleOutputCP(letters);
    return static_cast<int>(code);
}
