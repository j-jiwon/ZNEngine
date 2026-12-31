#include "ZNFramework/Core/ZNDownload.h"
#include <memory>
#include <windows.h>
#include <winhttp.h>

using namespace ZNFramework;

namespace
{
	struct Close { void operator()(void* handle) const { ::WinHttpCloseHandle(handle); } };
	using Handle = std::unique_ptr<void, Close>;

	constexpr int kWait = 8000;   // milliseconds
}

DownloadResult ZNFramework::Download(const std::string& url, std::vector<uint8>& bytes)
{
	bytes.clear();
	// Keeps its connections open for the next ones. Many threads may use it.
	static const Handle session = [] {
		Handle made(::WinHttpOpen(L"GlobeViewer/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
		DWORD http2 = WINHTTP_PROTOCOL_FLAG_HTTP2;   // many at once over one connection, where the server can
		if (made)
			::WinHttpSetOption(made.get(), WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &http2, sizeof(http2));
		return made;
	}();
	if (!session)
		return DownloadResult::Failed;

	const std::wstring wide(url.begin(), url.end());   // addresses are plain letters
	wchar_t host[256] = {};
	URL_COMPONENTS parts = { sizeof(parts) };
	parts.lpszHostName = host;
	parts.dwHostNameLength = ARRAYSIZE(host);
	parts.dwUrlPathLength = parts.dwExtraInfoLength = static_cast<DWORD>(-1);
	if (!::WinHttpCrackUrl(wide.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS)
		return DownloadResult::Failed;

	const Handle server(::WinHttpConnect(session.get(), host, parts.nPort, 0));
	const Handle request(server ? ::WinHttpOpenRequest(server.get(), L"GET", parts.lpszUrlPath, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) : nullptr);
	if (!request || !::WinHttpSetTimeouts(request.get(), kWait, kWait, kWait, kWait)
		|| !::WinHttpSendRequest(request.get(), nullptr, 0, nullptr, 0, 0, 0) || !::WinHttpReceiveResponse(request.get(), nullptr))
		return DownloadResult::Failed;

	DWORD status = 0, size = sizeof(status);
	if (!::WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr))
		return DownloadResult::Failed;
	if (status != 200)
		return status == 404 ? DownloadResult::NotThere : DownloadResult::Failed;

	for (;;)
	{
		DWORD waiting = 0, read = 0;
		if (!::WinHttpQueryDataAvailable(request.get(), &waiting))
			return DownloadResult::Failed;
		if (waiting == 0)
			return bytes.empty() ? DownloadResult::Failed : DownloadResult::Done;
		const size_t before = bytes.size();
		bytes.resize(before + waiting);
		if (!::WinHttpReadData(request.get(), bytes.data() + before, waiting, &read))
			return DownloadResult::Failed;
		bytes.resize(before + read);
	}
}
