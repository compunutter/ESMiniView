#pragma once

#include "Scene.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace ESMiniView
{

// Loads views on its own thread, so that reading a sector file never holds up EuroScope.
// A new request replaces one that has not been delivered yet.
class SceneLoader
{
public:
	SceneLoader() = default;
	~SceneLoader();
	SceneLoader(const SceneLoader&) = delete;
	SceneLoader& operator=(const SceneLoader&) = delete;

	// Posts the message to the window once the result can be collected.
	void Request(const std::string& profile, const std::string& view, HWND window, UINT message);
	void Cancel();

	// The result of the latest request. False when there is none, or it was replaced.
	bool Take(std::shared_ptr<const Scene>& scene, std::string& failure);

private:
	struct Job
	{
		unsigned number = 0;
		std::string profile;
		std::string view;
		HWND window = NULL;
		UINT message = 0;
	};

	void Run();

	std::mutex m_Mutex;
	std::condition_variable m_Wake;
	std::thread m_Thread;
	Job m_Job;
	unsigned m_Started = 0;		// number of the job last picked up
	unsigned m_Finished = 0;	// number of the job the result belongs to
	std::shared_ptr<const Scene> m_Scene;
	std::string m_Failure;
	bool m_Stop = false;
};

} // namespace ESMiniView
