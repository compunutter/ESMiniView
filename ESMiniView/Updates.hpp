#pragma once

#include <memory>
#include <string>
#include <vector>

namespace ESMiniView
{

extern const char kVersion[];	// of this plugin
extern const char kReleases[];	// the page with the latest release

// Asks GitHub which version is the latest, on a thread of its own so that EuroScope never
// waits for it. Nothing is downloaded, and nothing sent but the request.
class UpdateCheck
{
public:
	void Start();

	// True once for each Start, when there is an answer: a version such as "1.4.0", or
	// nothing if GitHub could not be reached.
	bool Finished(std::string& version);

	static std::string VersionIn(const std::string& address);	// ".../tag/v1.4.0"
	static bool IsNewer(const std::string& version, const std::string& than);

private:
	struct Answer;
	std::shared_ptr<Answer> m_Answer;
};

// Whether to look when EuroScope starts. It does unless one of these files is there, so
// whoever makes a pack can turn it off for everyone who gets it. The first is next to the
// DLL, the second in EuroScope's data folder for when the first cannot be written.
std::vector<std::string> NoUpdateFiles();
bool ChecksAtStart(const std::vector<std::string>& files);
bool SetChecksAtStart(const std::vector<std::string>& files, bool on);	// false if it could not be saved

} // namespace ESMiniView
