#include "Updates.hpp"

#include "Paths.hpp"
#include "Version.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <thread>

#pragma comment(lib, "winhttp.lib")

namespace ESMiniView
{

const char kVersion[] = ESMINIVIEW_VERSION;
const char kReleases[] = "https://github.com/compunutter/ESMiniView/releases/latest";

namespace
{

const wchar_t kHost[] = L"github.com";
const wchar_t kPath[] = L"/compunutter/ESMiniView/releases/latest";

struct Closer
{
	typedef void* pointer;
	void operator()(void* handle) const { WinHttpCloseHandle(handle); }
};
typedef std::unique_ptr<void, Closer> Handle;

// The page of the latest release is a redirection to the one of its version. Unlike GitHub's
// API this has no limit that the users behind one address would share.
std::string AskGitHub()
{
	const Handle session(WinHttpOpen(L"ESMiniView", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0));
	if (!session)
		return std::string();
	WinHttpSetTimeouts(session.get(), 10000, 10000, 10000, 10000);
	const Handle connection(WinHttpConnect(session.get(), kHost, INTERNET_DEFAULT_HTTPS_PORT, 0));
	if (!connection)
		return std::string();
	const Handle request(WinHttpOpenRequest(connection.get(), L"HEAD", kPath, NULL, NULL, NULL, WINHTTP_FLAG_SECURE));
	if (!request)
		return std::string();
	DWORD off = WINHTTP_DISABLE_REDIRECTS;
	WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof(off));
	wchar_t location[1000] = L"";
	DWORD size = sizeof(location);
	if (!WinHttpSendRequest(request.get(), NULL, 0, NULL, 0, 0, 0) || !WinHttpReceiveResponse(request.get(), NULL)
		|| !WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_LOCATION, NULL, location, &size, NULL))
		return std::string();
	char address[1000] = "";
	if (WideCharToMultiByte(CP_ACP, 0, location, -1, address, sizeof(address), NULL, NULL) == 0)
		return std::string();
	return UpdateCheck::VersionIn(address);
}

bool Numbers(const std::string& version, int (&numbers)[3])
{
	char more = 0;
	return version.find_first_not_of("0123456789.") == std::string::npos
		&& sscanf_s(version.c_str(), "%4d.%4d.%4d%c", &numbers[0], &numbers[1], &numbers[2], &more, 1) == 3;
}

std::string PluginFolder()
{
	HMODULE module = NULL;
	char path[2048] = "";
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, kVersion, &module))
		return std::string();
	const DWORD length = GetModuleFileNameA(module, path, sizeof(path));
	return length == 0 || length >= sizeof(path) ? std::string() : DirectoryOf(path);
}

bool WriteNote(const std::string& path)
{
	const std::string note = "While this file is here, ESMiniView does not look for a new version when EuroScope starts.\r\n";
	const HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	DWORD written = 0;
	WriteFile(file, note.data(), static_cast<DWORD>(note.size()), &written, NULL);
	CloseHandle(file);
	return true;	// only its being there counts
}

} // namespace

struct UpdateCheck::Answer
{
	std::atomic<bool> there{ false };
	std::string version;
};

void UpdateCheck::Start()
{
	if (m_Answer != nullptr)
		return;
	m_Answer = std::make_shared<Answer>();

	// It may outlive the plugin. The runtime keeps the DLL loaded for as long as it runs.
	std::thread([answer = m_Answer]
	{
		answer->version = AskGitHub();
		answer->there = true;
	}).detach();
}

bool UpdateCheck::Finished(std::string& version)
{
	if (m_Answer == nullptr || !m_Answer->there)
		return false;
	version = m_Answer->version;
	m_Answer.reset();
	return true;
}

std::string UpdateCheck::VersionIn(const std::string& address)
{
	const std::string before = "/releases/tag/v";
	const std::size_t at = address.rfind(before);
	const std::string version = at == std::string::npos ? std::string() : address.substr(at + before.size());
	int numbers[3];
	return Numbers(version, numbers) ? version : std::string();
}

bool UpdateCheck::IsNewer(const std::string& version, const std::string& than)
{
	int left[3];
	int right[3];
	if (!Numbers(version, left) || !Numbers(than, right))
		return false;
	return std::lexicographical_compare(right, right + 3, left, left + 3);
}

std::vector<std::string> NoUpdateFiles()
{
	std::vector<std::string> files;
	for (const std::string& folder : { PluginFolder(), EuroScopeDataDirectory() })
		if (!folder.empty())
			files.push_back(folder + "\\ESMiniView-no-update-check.txt");
	return files;
}

bool ChecksAtStart(const std::vector<std::string>& files)
{
	return std::none_of(files.begin(), files.end(), &FileExists);
}

bool SetChecksAtStart(const std::vector<std::string>& files, bool on)
{
	if (on)
	{
		for (const std::string& file : files)
			DeleteFileA(file.c_str());
	}
	else if (ChecksAtStart(files))
	{
		for (const std::string& file : files)
			if (WriteNote(file))
				break;
	}
	return ChecksAtStart(files) == on;
}

} // namespace ESMiniView
