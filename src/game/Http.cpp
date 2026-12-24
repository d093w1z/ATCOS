#include "Http.hpp"

#include <stdexcept>

#ifdef ATCOS_HAS_CURL
#include <curl/curl.h>

#include <memory>

namespace
{
size_t AppendBody(char* data, size_t size, size_t count, void* body)
{
    static_cast<std::string*>(body)->append(data, size * count);
    return size * count;
}
}  // namespace

std::string HttpSend(const HttpRequest& request)
{
    static const bool kInitialised = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    if (!kInitialised) throw std::runtime_error("libcurl failed to initialise");

    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(),
                                                                    curl_easy_cleanup);
    if (!curl) throw std::runtime_error("libcurl: no handle");

    std::string body;
    curl_slist* headers = nullptr;
    for (const auto& h : request.headers) headers = curl_slist_append(headers, h.c_str());
    const std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headerList(
        headers, curl_slist_free_all);
    curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers);
    if (request.form) curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, request.form->c_str());
    curl_easy_setopt(curl.get(), CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "ATCOS");
    curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);  // required off the main thread
    curl_easy_setopt(curl.get(), CURLOPT_ACCEPT_ENCODING, "");  // gzip if offered
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, AppendBody);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &body);

    if (const CURLcode rc = curl_easy_perform(curl.get()); rc != CURLE_OK)
        throw std::runtime_error(curl_easy_strerror(rc));
    long status = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
    if (status >= 400) throw std::runtime_error("HTTP " + std::to_string(status));
    return body;
}
#else
std::string HttpSend(const HttpRequest&)
{
    throw std::runtime_error("built without libcurl");
}
#endif
