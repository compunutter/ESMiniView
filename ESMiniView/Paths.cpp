#include "Paths.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cctype>
#include <vector>

namespace ESMiniView
{

bool FileExists(const std::string& path)
{
	if (path.empty())
		return false;
	const DWORD attributes = GetFileAttributesA(path.c_str());
	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool ReadWholeFile(const std::string& path, std::string& text)
{
	text.clear();
	const HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;

	LARGE_INTEGER size;
	bool ok = GetFileSizeEx(file, &size) && size.QuadPart < 512LL * 1024 * 1024;
	if (ok && size.QuadPart > 0)
	{
		text.resize(static_cast<std::size_t>(size.QuadPart));
		DWORD read = 0;
		ok = ReadFile(file, &text[0], static_cast<DWORD>(text.size()), &read, NULL) != FALSE;
		text.resize(ok ? read : 0);
	}
	CloseHandle(file);

	if (text.size() >= 3 && text.compare(0, 3, "\xEF\xBB\xBF") == 0)
		text.erase(0, 3);
	return ok;
}

bool WriteWholeFile(const std::string& path, const std::string& text)
{
	const std::string draft = path + "." + std::to_string(GetCurrentProcessId()) + ".tmp";
	const HANDLE file = CreateFileA(draft.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	DWORD written = 0;
	const bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, NULL) && written == text.size();
	CloseHandle(file);
	if (ok && MoveFileExA(draft.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
		return true;
	DeleteFileA(draft.c_str());
	return false;
}

unsigned long long FileStamp(const std::string& path)
{
	WIN32_FILE_ATTRIBUTE_DATA info;
	if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &info))
		return 0;
	return (static_cast<unsigned long long>(info.ftLastWriteTime.dwHighDateTime) << 32)
		| info.ftLastWriteTime.dwLowDateTime;
}

std::string DirectoryOf(const std::string& path)
{
	const std::size_t slash = path.find_last_of("\\/");
	return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

std::string FileName(const std::string& path)
{
	const std::size_t slash = path.find_last_of("\\/");
	return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string StemOf(const std::string& path)
{
	const std::string name = FileName(path);
	const std::size_t dot = name.find_last_of('.');
	return dot == std::string::npos ? name : name.substr(0, dot);
}

std::string FullPath(const std::string& path)
{
	char buffer[2048];
	const DWORD length = GetFullPathNameA(path.c_str(), sizeof(buffer), buffer, NULL);
	return length == 0 || length >= sizeof(buffer) ? path : std::string(buffer, length);
}

std::string Lower(std::string text)
{
	for (char& character : text)
		character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
	return text;
}

std::string Trim(const std::string& text)
{
	const char* blanks = " \t\r\n";
	const std::size_t begin = text.find_first_not_of(blanks);
	if (begin == std::string::npos)
		return std::string();
	return text.substr(begin, text.find_last_not_of(blanks) - begin + 1);
}

bool SamePath(const std::string& left, const std::string& right)
{
	return Lower(FullPath(left)) == Lower(FullPath(right));
}

std::string EuroScopeDataDirectory()
{
	char folder[MAX_PATH];
	if (SHGetFolderPathA(NULL, CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT, folder) != S_OK)
		return std::string();
	return std::string(folder) + "\\EuroScope";
}

std::vector<std::string> PluginFiles(const std::string& name)
{
	std::vector<std::string> files;
	HMODULE module = NULL;
	char path[2048] = "";
	if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCSTR>(&PluginFiles), &module))
	{
		const DWORD length = GetModuleFileNameA(module, path, sizeof(path));
		if (length > 0 && length < sizeof(path))
			files.push_back(DirectoryOf(path) + "\\" + name);
	}
	if (!EuroScopeDataDirectory().empty())
		files.push_back(EuroScopeDataDirectory() + "\\" + name);
	return files;
}

std::string ResolveReference(const std::string& profileDirectory, const std::string& reference)
{
	const std::string value = Trim(reference);
	if (value.empty())
		return std::string();
	if (value.size() > 1 && (value[1] == ':' || (value[0] == '\\' && value[1] == '\\')))
		return FullPath(value);

	const bool rooted = value[0] == '\\' || value[0] == '/';
	const std::string tail = rooted ? value : "\\" + value;

	std::vector<std::string> bases;
	const std::string data = EuroScopeDataDirectory();
	if (rooted)
	{
		bases.push_back(profileDirectory);
		bases.push_back(data);
	}
	else
	{
		// A pack need not be installed under the data folder, so also walk up from the
		// profile: "UK\Data\x" may sit beside any of its parents.
		bases.push_back(data);
		for (std::string parent = profileDirectory; !parent.empty(); parent = DirectoryOf(parent))
			bases.push_back(parent);
	}

	for (const std::string& base : bases)
	{
		const std::string candidate = FullPath(base + tail);
		if (FileExists(candidate))
			return candidate;
	}
	return FullPath(bases.front() + tail);
}

std::string NewestSectorLike(const std::string& missing)
{
	const std::string directory = DirectoryOf(missing);
	std::string stem = StemOf(missing);
	const std::size_t digits = stem.find_first_of("0123456789");
	if (digits != std::string::npos)
		stem.resize(digits);
	if (directory.empty() || stem.empty())
		return std::string();

	WIN32_FIND_DATAA found;
	const HANDLE search = FindFirstFileA((directory + "\\" + stem + "*.sct").c_str(), &found);
	if (search == INVALID_HANDLE_VALUE)
		return std::string();

	std::string best;
	do
	{
		// Cycle numbers are zero padded, so the greatest name is also the latest cycle.
		if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0
			&& (best.empty() || Lower(best) < Lower(found.cFileName)))
			best = found.cFileName;
	} while (FindNextFileA(search, &found));
	FindClose(search);
	return best.empty() ? std::string() : directory + "\\" + best;
}

std::string CommandLineProfile()
{
	int count = 0;
	LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
	if (arguments == NULL)
		return std::string();

	std::string result;
	for (int i = 1; i < count && result.empty(); ++i)
	{
		char buffer[2048];
		if (WideCharToMultiByte(CP_ACP, 0, arguments[i], -1, buffer, sizeof(buffer), NULL, NULL) == 0)
			continue;
		const std::string argument = buffer;
		if (argument.size() > 4 && Lower(argument.substr(argument.size() - 4)) == ".prf" && FileExists(argument))
			result = FullPath(argument);
	}
	LocalFree(arguments);
	return result;
}

std::string RegistryProfile()
{
	char buffer[2048];
	DWORD size = sizeof(buffer);
	if (RegGetValueA(HKEY_CURRENT_USER, "Software\\Csernak Gergely\\EuroScope\\Settings", "LastProfile",
			RRF_RT_REG_SZ, NULL, buffer, &size) != ERROR_SUCCESS)
		return std::string();
	return buffer;
}

} // namespace ESMiniView
