#include "app.hpp"

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);

    string app_home = util::find_app_home(util::executable_dir(argv[0]));
    util::load_dotenv(util::join_path(app_home, ".env"));

    string db_path = std::getenv("EASYTRACKER_DB") ? std::getenv("EASYTRACKER_DB") : "easytracker.db";
    db_path = util::resolve_app_path(app_home, db_path);
    string api_key = std::getenv("GOOGLE_API_KEY") ? std::getenv("GOOGLE_API_KEY") : "";
    string model = std::getenv("GEMINI_MODEL") ? std::getenv("GEMINI_MODEL") : "gemini-2.5-flash";
    int port = std::getenv("PORT") ? std::atoi(std::getenv("PORT")) : 5000;
    if (argc >= 2) port = std::atoi(argv[1]);

    curl_global_init(CURL_GLOBAL_DEFAULT);
    try {
        Database db(db_path);
        SessionManager sessions;
        NutricaoAIService ai(api_key, model);
        PageRenderer pages(util::join_path(app_home, "templates"));
        EasyTrackerApp app(db, sessions, ai, pages, util::join_path(app_home, "static"));
        if (api_key.empty()) {
            std::cerr << "Aviso: GOOGLE_API_KEY não encontrada. O app vai usar estimativas locais.\n";
        }
        std::cerr << "EasyTracker iniciado. Abra http://127.0.0.1:" << port << " no navegador.\n";
        HttpServer server(port, app);
        server.run();
    } catch (const std::exception& e) {
        std::cerr << "Falha ao iniciar EasyTracker C++: " << e.what() << "\n";
        curl_global_cleanup();
        return 1;
    }
    curl_global_cleanup();
    return 0;
}
