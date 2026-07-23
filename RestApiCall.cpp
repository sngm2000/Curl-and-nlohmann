#include <iostream>
#include <string>
#include <curl/curl.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

// ---------------------------------------------------------------
// libcurl hands the response body over in chunks as bytes arrive.
// This is called repeatedly; we glue the chunks into one string.
// ---------------------------------------------------------------
static size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) 
{
    size_t total = size * nmemb;
    static_cast<std::string*>(userdata)->append(ptr, total);
    return total;   // must return bytes handled, or curl aborts
}

// ---------------------------------------------------------------
// What every call gives back
// ---------------------------------------------------------------
struct HttpResponse 
{
    long        status = 0;   // 200, 404, 500 ... 0 if never got that far
    std::string body;         // response text, usually JSON
    std::string error;        // network failure text, empty if fine
};

// ---------------------------------------------------------------
// One function for GET, POST, PUT, PATCH, DELETE
// ---------------------------------------------------------------
HttpResponse request(const std::string& method,const std::string& url,const std::string& payload = "",const std::string& token = "") 
{
    HttpResponse out;

    CURL* curl = curl_easy_init();
    if (!curl) 
    {
        out.error = "curl_easy_init failed";
        return out;
    }

    struct curl_slist* headers = nullptr;
    if (!payload.empty())
        headers = curl_slist_append(headers, "Content-Type: application/json");
    if (!token.empty())
        headers = curl_slist_append(headers, ("Authorization: Bearer " + token).c_str());
    headers = curl_slist_append(headers, "Accept: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out.body);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "cpp-learner/1.0");

    // payload stays alive until this function returns, which is after
    // curl_easy_perform — libcurl only stores the pointer, it does not copy
    if (!payload.empty())
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());

    CURLcode res = curl_easy_perform(curl);

    if (res != CURLE_OK)
        out.error = curl_easy_strerror(res);
    else
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &out.status);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return out;
}

// ---------------------------------------------------------------
// Small helper so main stays readable
// ---------------------------------------------------------------
void show(const std::string& label, const HttpResponse& r) 
{
    std::cout << "\n=== " << label << " ===\n";
    if (!r.error.empty()) 
    {
        std::cout << "Network error: " << r.error << "\n";
        return;
    }
    std::cout << "Status: " << r.status << "\n";
    if (r.body.empty()) 
    {
        std::cout << "(empty body)\n";
        return;
    }
    try 
    {
        json data = json::parse(r.body);
        std::cout << data.dump(2) << "\n";      // pretty print, 2-space indent
    }
    catch (const json::parse_error&) 
    {
        std::cout << r.body << "\n";            // not JSON, print raw
    }
}

int main() 
{
    curl_global_init(CURL_GLOBAL_DEFAULT);

    const std::string BASE = "https://jsonplaceholder.typicode.com";

    // 1 - GET one item, path parameter
    HttpResponse r1 = request("GET", BASE + "/users/1");
    if (r1.error.empty() && r1.status == 200) 
    {
        json u = json::parse(r1.body);
        std::cout << "\n=== GET /users/1 ===\n";
        std::cout << "Name:  " << u["name"].get<std::string>() << "\n";
        std::cout << "Email: " << u["email"].get<std::string>() << "\n";
        std::cout << "City:  " << u["address"]["city"].get<std::string>() << "\n";
    }
    else 
    {
        show("GET /users/1", r1);
    }

    // 2 - GET a list, then loop the array
    HttpResponse r2 = request("GET", BASE + "/users");
    if (r2.error.empty() && r2.status == 200) 
    {
        json users = json::parse(r2.body);
        std::cout << "\n=== GET /users  (" << users.size() << " items) ===\n";
        for (const auto& u : users)
            std::cout << u["id"] << " - " << u["name"].get<std::string>() << "\n";
    }

    // 3 - GET with a query parameter
    show("GET /posts?userId=1&_limit=3",
        request("GET", BASE + "/posts?userId=1&_limit=3"));

    // 4 - GET something missing, expect 404
    show("GET /users/9999", request("GET", BASE + "/users/9999"));

    // 5 - POST, expect 201
    json newPost = {
        {"title",  "My first post"},
        {"body",   "Learning REST from C++"},
        {"userId", 1}
    };
    std::string payload = newPost.dump();
    show("POST /posts", request("POST", BASE + "/posts", payload));

    // 6 - PUT, full replacement
    json replaced = {
        {"id",     1},
        {"title",  "Replaced title"},
        {"body",   "Everything overwritten"},
        {"userId", 1}
    };
    std::string putPayload = replaced.dump();
    show("PUT /posts/1", request("PUT", BASE + "/posts/1", putPayload));

    // 7 - PATCH, partial update
    json patch = { {"title", "Only the title changed"} };
    std::string patchPayload = patch.dump();
    show("PATCH /posts/1", request("PATCH", BASE + "/posts/1", patchPayload));

    // 8 - DELETE
    show("DELETE /posts/1", request("DELETE", BASE + "/posts/1"));

    curl_global_cleanup();
    std::cout << "\nDone.\n";
    return 0;
}