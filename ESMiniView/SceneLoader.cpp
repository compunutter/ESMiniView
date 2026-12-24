#include "SceneLoader.hpp"

#include <exception>

namespace ESMiniView
{

SceneLoader::~SceneLoader()
{
	{
		const std::lock_guard<std::mutex> lock(m_Mutex);
		m_Stop = true;
	}
	m_Wake.notify_all();
	if (m_Thread.joinable())
		m_Thread.join();
}

void SceneLoader::Request(const std::string& profile, const std::string& view, HWND window, UINT message)
{
	{
		const std::lock_guard<std::mutex> lock(m_Mutex);
		++m_Job.number;
		m_Job.profile = profile;
		m_Job.view = view;
		m_Job.window = window;
		m_Job.message = message;
		m_Scene.reset();
	}
	if (!m_Thread.joinable())
		m_Thread = std::thread(&SceneLoader::Run, this);
	m_Wake.notify_all();
}

void SceneLoader::Cancel()
{
	const std::lock_guard<std::mutex> lock(m_Mutex);
	m_Started = ++m_Job.number;
	m_Scene.reset();
}

bool SceneLoader::Take(std::shared_ptr<const Scene>& scene, std::string& failure)
{
	const std::lock_guard<std::mutex> lock(m_Mutex);
	if (m_Finished == 0 || m_Finished != m_Job.number)
		return false;
	scene = std::move(m_Scene);
	failure = m_Failure;
	m_Scene.reset();
	m_Finished = 0;
	return true;
}

void SceneLoader::Run()
{
	std::unique_lock<std::mutex> lock(m_Mutex);
	for (;;)
	{
		m_Wake.wait(lock, [this] { return m_Stop || m_Started != m_Job.number; });
		if (m_Stop)
			return;
		const Job job = m_Job;
		m_Started = job.number;
		lock.unlock();

		// Nothing may escape from here: an exception leaving a thread ends EuroScope.
		std::shared_ptr<const Scene> scene;
		std::string failure;
		try
		{
			scene = BuildScene(job.profile, job.view, failure);
		}
		catch (const std::exception& error)
		{
			scene.reset();
			failure = std::string("Loading failed: ") + error.what();
		}

		lock.lock();
		if (!m_Stop && job.number == m_Job.number)
		{
			m_Scene = scene;
			m_Failure = failure;
			m_Finished = job.number;
			PostMessageA(job.window, job.message, 0, 0);
		}
	}
}

} // namespace ESMiniView
