#pragma once

// EasyTracker C++ web port
// Rotas, layout, SQLite, autenticação, CSRF e integração Gemini equivalentes ao projeto Flask original.
// Build: make

#include <arpa/inet.h>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <regex>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <limits.h>

#include <curl/curl.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <sqlite3.h>

using std::string;

namespace util {

string read_file(const string& path, bool binary = false) {
    std::ios::openmode mode = std::ios::in;
    if (binary) mode |= std::ios::binary;
    std::ifstream f(path, mode);
    if (!f) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void write_file(const string& path, const string& content) {
    std::ofstream f(path, std::ios::binary);
    f << content;
}

bool file_exists(const string& path) {
    struct stat st{};
    return !path.empty() && stat(path.c_str(), &st) == 0;
}

bool is_absolute_path(const string& path) {
    return !path.empty() && path[0] == '/';
}

string join_path(const string& base, const string& part) {
    if (part.empty()) return base;
    if (is_absolute_path(part)) return part;
    if (base.empty() || base == ".") return part;
    if (base.back() == '/') return base + part;
    return base + "/" + part;
}

string dirname_of(const string& path) {
    size_t pos = path.find_last_of('/');
    if (pos == string::npos) return ".";
    if (pos == 0) return "/";
    return path.substr(0, pos);
}

string executable_dir(const char* argv0) {
    char buf[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0) {
        buf[len] = '\0';
        return dirname_of(buf);
    }
    if (argv0 && std::strchr(argv0, '/')) return dirname_of(argv0);
    return ".";
}

string home_dir() {
    const char* h = std::getenv("HOME");
    return h ? string(h) : string();
}

string find_app_home(const string& exe_dir) {
    const char* env_home = std::getenv("EASYTRACKER_HOME");
    if (env_home && file_exists(join_path(env_home, "templates/estilos.html"))) return env_home;

    if (file_exists("templates/estilos.html")) return ".";
    if (!exe_dir.empty() && file_exists(join_path(exe_dir, "templates/estilos.html"))) return exe_dir;

    string home = home_dir();
    if (!home.empty()) {
        string user_data = join_path(home, ".local/share/easytracker");
        if (file_exists(join_path(user_data, "templates/estilos.html"))) return user_data;
    }

    if (file_exists("/usr/local/share/easytracker/templates/estilos.html")) return "/usr/local/share/easytracker";
    return ".";
}

string resolve_app_path(const string& app_home, const string& path) {
    if (path.empty() || is_absolute_path(path)) return path;
    return join_path(app_home, path);
}

string trim(const string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

string lower(string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool starts_with(const string& s, const string& p) {
    return s.rfind(p, 0) == 0;
}

void replace_all(string& s, const string& from, const string& to) {
    if (from.empty()) return;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
}

string html_escape(const string& x) {
    string out;
    out.reserve(x.size());
    for (char ch : x) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#x27;"; break;
            default: out += ch; break;
        }
    }
    return out;
}

string json_escape(const string& x) {
    string out;
    for (unsigned char c : x) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    std::ostringstream ss;
                    ss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << int(c);
                    out += ss.str();
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

string url_decode(const string& s) {
    string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') out += ' ';
        else if (s[i] == '%' && i + 2 < s.size()) {
            char h[3] = {s[i + 1], s[i + 2], 0};
            char* end = nullptr;
            long v = std::strtol(h, &end, 16);
            if (end && *end == 0) { out += static_cast<char>(v); i += 2; }
            else out += s[i];
        } else out += s[i];
    }
    return out;
}

string url_encode(const string& s) {
    std::ostringstream out;
    out << std::hex << std::uppercase;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') out << c;
        else out << '%' << std::setw(2) << std::setfill('0') << int(c);
    }
    return out.str();
}

std::map<string, string> parse_urlencoded(const string& body) {
    std::map<string, string> m;
    size_t pos = 0;
    while (pos <= body.size()) {
        size_t amp = body.find('&', pos);
        string part = body.substr(pos, amp == string::npos ? string::npos : amp - pos);
        size_t eq = part.find('=');
        string k = url_decode(eq == string::npos ? part : part.substr(0, eq));
        string v = eq == string::npos ? "" : url_decode(part.substr(eq + 1));
        if (!k.empty()) m[k] = v;
        if (amp == string::npos) break;
        pos = amp + 1;
    }
    return m;
}

string now_date() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[16];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    return buf;
}

string now_time_hm() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[8];
    std::strftime(buf, sizeof(buf), "%H:%M", &tm);
    return buf;
}

string random_hex(size_t bytes) {
    std::vector<unsigned char> buf(bytes);
    if (RAND_bytes(buf.data(), static_cast<int>(buf.size())) != 1) {
        std::random_device rd;
        for (auto& b : buf) b = static_cast<unsigned char>(rd());
    }
    static const char* hex = "0123456789abcdef";
    string out;
    out.reserve(bytes * 2);
    for (unsigned char b : buf) { out += hex[b >> 4]; out += hex[b & 0xF]; }
    return out;
}

string random_salt(size_t len = 16) {
    static const string chars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    std::vector<unsigned char> buf(len);
    RAND_bytes(buf.data(), static_cast<int>(buf.size()));
    string out;
    for (unsigned char b : buf) out += chars[b % chars.size()];
    return out;
}

string to_hex(const std::vector<unsigned char>& v) {
    static const char* hex = "0123456789abcdef";
    string out;
    out.reserve(v.size() * 2);
    for (unsigned char b : v) { out += hex[b >> 4]; out += hex[b & 0xF]; }
    return out;
}

std::vector<unsigned char> from_hex(const string& hex) {
    std::vector<unsigned char> out;
    if (hex.size() % 2) return out;
    out.reserve(hex.size() / 2);
    for (size_t i = 0; i < hex.size(); i += 2) {
        char h[3] = {hex[i], hex[i + 1], 0};
        char* end = nullptr;
        long v = std::strtol(h, &end, 16);
        if (!end || *end) return {};
        out.push_back(static_cast<unsigned char>(v));
    }
    return out;
}

bool timing_safe_equal(const string& a, const string& b) {
    if (a.size() != b.size()) return false;
    return CRYPTO_memcmp(a.data(), b.data(), a.size()) == 0;
}

string fmt_num(double n) {
    if (std::fabs(n - std::round(n)) < 1e-9) {
        std::ostringstream ss; ss << static_cast<long long>(std::llround(n)); return ss.str();
    }
    std::ostringstream ss; ss << std::fixed << std::setprecision(1) << n; return ss.str();
}

string mime_for(const string& path) {
    if (path.size() >= 5 && path.substr(path.size() - 5) == ".json") return "application/json; charset=utf-8";
    if (path.size() >= 4 && path.substr(path.size() - 4) == ".png") return "image/png";
    if (path.size() >= 5 && path.substr(path.size() - 5) == ".html") return "text/html; charset=utf-8";
    return "application/octet-stream";
}

void load_dotenv(const string& path) {
    std::ifstream f(path);
    if (!f) return;
    string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == string::npos) continue;
        string key = trim(line.substr(0, eq));
        string val = trim(line.substr(eq + 1));
        if (val.size() >= 2 && ((val.front() == '"' && val.back() == '"') || (val.front() == '\'' && val.back() == '\''))) {
            val = val.substr(1, val.size() - 2);
        }
        if (!key.empty() && std::getenv(key.c_str()) == nullptr) setenv(key.c_str(), val.c_str(), 0);
    }
}

} // namespace util

#include "models.hpp"

class Database {
public:
    explicit Database(string path) : path_(std::move(path)) {
        if (sqlite3_open(path_.c_str(), &db_) != SQLITE_OK) {
            string e = sqlite3_errmsg(db_);
            sqlite3_close(db_);
            throw std::runtime_error("Erro ao abrir SQLite: " + e);
        }
        exec("PRAGMA foreign_keys = ON;");
        init();
    }
    ~Database() { if (db_) sqlite3_close(db_); }

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    sqlite3* raw() { return db_; }
    std::mutex& mutex() { return mutex_; }

    void exec(const string& sql) {
        char* err = nullptr;
        if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
            string e = err ? err : "erro desconhecido";
            sqlite3_free(err);
            throw std::runtime_error("SQLite exec falhou: " + e);
        }
    }

private:
    void init() {
        std::lock_guard<std::mutex> lock(mutex_);
        exec_unlocked("PRAGMA foreign_keys = ON;");

        // Migração do schema antigo do app original baseado em sessão.
        if (table_has_column("refeicoes", "sessao_id")) {
            exec_unlocked("DROP TABLE IF EXISTS refeicoes; DROP TABLE IF EXISTS sessoes;");
        }

        const char* ddl = R"SQL(
CREATE TABLE IF NOT EXISTS usuarios (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    email       TEXT    NOT NULL UNIQUE COLLATE NOCASE,
    nome        TEXT    NOT NULL,
    senha_hash  TEXT    NOT NULL,
    sexo        TEXT,
    peso        REAL,
    altura      INTEGER,
    idade       INTEGER,
    objetivo    TEXT,
    tmb         REAL,
    criado_em   TEXT    NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%S', 'now', 'localtime'))
);

CREATE TABLE IF NOT EXISTS refeicoes (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    usuario_id   INTEGER NOT NULL REFERENCES usuarios(id) ON DELETE CASCADE,
    data         TEXT    NOT NULL,
    texto        TEXT    NOT NULL,
    proteinas    REAL    NOT NULL DEFAULT 0.0,
    carboidratos REAL    NOT NULL DEFAULT 0.0,
    gorduras     REAL    NOT NULL DEFAULT 0.0,
    calorias     REAL    NOT NULL DEFAULT 0.0,
    horario      TEXT    NOT NULL,
    criado_em    TEXT    NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%S', 'now', 'localtime'))
);

CREATE TABLE IF NOT EXISTS metas_diarias (
    usuario_id   INTEGER PRIMARY KEY REFERENCES usuarios(id) ON DELETE CASCADE,
    proteinas    REAL NOT NULL DEFAULT 150.0,
    carboidratos REAL NOT NULL DEFAULT 300.0,
    gorduras     REAL NOT NULL DEFAULT 70.0,
    calorias     REAL NOT NULL DEFAULT 2500.0,
    atualizado_em TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%S', 'now', 'localtime'))
);

CREATE INDEX IF NOT EXISTS idx_refeicoes_usuario_data
    ON refeicoes (usuario_id, data);
)SQL";
        exec_unlocked(ddl);

        add_column_if_missing("usuarios", "sexo", "TEXT");
        add_column_if_missing("usuarios", "peso", "REAL");
        add_column_if_missing("usuarios", "altura", "INTEGER");
        add_column_if_missing("usuarios", "idade", "INTEGER");
        add_column_if_missing("usuarios", "objetivo", "TEXT");
        add_column_if_missing("usuarios", "tmb", "REAL");
    }

    void exec_unlocked(const string& sql) {
        char* err = nullptr;
        if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
            string e = err ? err : "erro desconhecido";
            sqlite3_free(err);
            throw std::runtime_error("SQLite exec falhou: " + e);
        }
    }

    bool table_has_column(const string& table, const string& col) {
        string sql = "PRAGMA table_info(" + table + ")";
        sqlite3_stmt* st = nullptr;
        bool found = false;
        if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
            while (sqlite3_step(st) == SQLITE_ROW) {
                const unsigned char* name = sqlite3_column_text(st, 1);
                if (name && col == reinterpret_cast<const char*>(name)) { found = true; break; }
            }
        }
        sqlite3_finalize(st);
        return found;
    }

    void add_column_if_missing(const string& table, const string& col, const string& type) {
        if (!table_has_column(table, col)) {
            exec_unlocked("ALTER TABLE " + table + " ADD COLUMN " + col + " " + type);
        }
    }

    string path_;
    sqlite3* db_ = nullptr;
    std::mutex mutex_;
};

namespace password {

std::vector<string> split(const string& s, char sep) {
    std::vector<string> out;
    size_t pos = 0;
    while (true) {
        size_t p = s.find(sep, pos);
        out.push_back(s.substr(pos, p == string::npos ? string::npos : p - pos));
        if (p == string::npos) break;
        pos = p + 1;
    }
    return out;
}

std::vector<unsigned char> scrypt_key(const string& password, const string& salt, uint64_t N, uint64_t r, uint64_t p, size_t len) {
    std::vector<unsigned char> out(len);
    // WerkZeug scrypt:32768:8:1 usa 64 bytes de chave. maxmem alto evita falha no OpenSSL.
    if (EVP_PBE_scrypt(password.c_str(), password.size(),
                       reinterpret_cast<const unsigned char*>(salt.data()), salt.size(),
                       N, r, p, 1024ULL * 1024ULL * 1024ULL, out.data(), out.size()) != 1) {
        throw std::runtime_error("EVP_PBE_scrypt falhou");
    }
    return out;
}

string generate_hash(const string& senha) {
    string salt = util::random_salt(16);
    auto key = scrypt_key(senha, salt, 32768, 8, 1, 64);
    return "scrypt:32768:8:1$" + salt + "$" + util::to_hex(key);
}

bool check_hash(const string& stored, const string& senha) {
    try {
        auto parts = split(stored, '$');
        if (parts.size() != 3) return false;
        string method = parts[0], salt = parts[1], expected_hex = parts[2];
        if (util::starts_with(method, "scrypt:")) {
            auto mp = split(method, ':');
            if (mp.size() != 4) return false;
            uint64_t N = std::stoull(mp[1]);
            uint64_t r = std::stoull(mp[2]);
            uint64_t p = std::stoull(mp[3]);
            auto expected = util::from_hex(expected_hex);
            if (expected.empty()) return false;
            auto key = scrypt_key(senha, salt, N, r, p, expected.size());
            return util::timing_safe_equal(util::to_hex(key), expected_hex);
        }
        if (util::starts_with(method, "pbkdf2:")) {
            auto mp = split(method, ':');
            if (mp.size() != 3) return false;
            const EVP_MD* md = nullptr;
            if (mp[1] == "sha256") md = EVP_sha256();
            else if (mp[1] == "sha1") md = EVP_sha1();
            else if (mp[1] == "sha512") md = EVP_sha512();
            else return false;
            int iterations = std::stoi(mp[2]);
            auto expected = util::from_hex(expected_hex);
            if (expected.empty()) return false;
            std::vector<unsigned char> out(expected.size());
            if (PKCS5_PBKDF2_HMAC(senha.c_str(), senha.size(),
                                  reinterpret_cast<const unsigned char*>(salt.data()), salt.size(),
                                  iterations, md, out.size(), out.data()) != 1) return false;
            return util::timing_safe_equal(util::to_hex(out), expected_hex);
        }
    } catch (...) {
        return false;
    }
    return false;
}

} // namespace password

class UsuarioStore {
public:
    explicit UsuarioStore(Database& db) : db_(db) {}

    std::optional<Usuario> criar(const string& email, const string& nome, const string& senha_hash,
                                 const string& sexo, std::optional<double> peso, std::optional<int> altura,
                                 std::optional<int> idade, const string& objetivo, std::optional<double> tmb) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = R"SQL(
INSERT INTO usuarios (email, nome, senha_hash, sexo, peso, altura, idade, objetivo, tmb)
VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
)SQL";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        bind_text(st, 1, util::lower(util::trim(email)));
        bind_text(st, 2, util::trim(nome));
        bind_text(st, 3, senha_hash);
        bind_nullable_text(st, 4, sexo);
        if (peso) sqlite3_bind_double(st, 5, *peso); else sqlite3_bind_null(st, 5);
        if (altura) sqlite3_bind_int(st, 6, *altura); else sqlite3_bind_null(st, 6);
        if (idade) sqlite3_bind_int(st, 7, *idade); else sqlite3_bind_null(st, 7);
        bind_nullable_text(st, 8, objetivo);
        if (tmb) sqlite3_bind_double(st, 9, *tmb); else sqlite3_bind_null(st, 9);
        int rc = sqlite3_step(st);
        sqlite3_finalize(st);
        if (rc == SQLITE_CONSTRAINT) return std::nullopt;
        if (rc != SQLITE_DONE) throw_db();
        int id = static_cast<int>(sqlite3_last_insert_rowid(db_.raw()));
        return Usuario{id, util::lower(util::trim(email)), util::trim(nome), senha_hash, sexo, peso, altura, idade, objetivo, tmb};
    }

    std::optional<Usuario> buscar_por_email(const string& email) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = "SELECT * FROM usuarios WHERE email = ?";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        bind_text(st, 1, util::lower(util::trim(email)));
        auto u = step_user(st);
        sqlite3_finalize(st);
        return u;
    }

    std::optional<Usuario> buscar_por_id(int id) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = "SELECT * FROM usuarios WHERE id = ?";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, id);
        auto u = step_user(st);
        sqlite3_finalize(st);
        return u;
    }

private:
    void throw_db() { throw std::runtime_error(sqlite3_errmsg(db_.raw())); }
    static void bind_text(sqlite3_stmt* st, int idx, const string& v) { sqlite3_bind_text(st, idx, v.c_str(), -1, SQLITE_TRANSIENT); }
    static void bind_nullable_text(sqlite3_stmt* st, int idx, const string& v) { if (v.empty()) sqlite3_bind_null(st, idx); else bind_text(st, idx, v); }
    static string col_text(sqlite3_stmt* st, int i) { const unsigned char* t = sqlite3_column_text(st, i); return t ? reinterpret_cast<const char*>(t) : ""; }
    static std::optional<double> col_double_opt(sqlite3_stmt* st, int i) { if (sqlite3_column_type(st, i) == SQLITE_NULL) return std::nullopt; return sqlite3_column_double(st, i); }
    static std::optional<int> col_int_opt(sqlite3_stmt* st, int i) { if (sqlite3_column_type(st, i) == SQLITE_NULL) return std::nullopt; return sqlite3_column_int(st, i); }

    std::optional<Usuario> step_user(sqlite3_stmt* st) {
        int rc = sqlite3_step(st);
        if (rc == SQLITE_ROW) {
            Usuario u;
            u.id = sqlite3_column_int(st, 0);           // id
            u.email = col_text(st, 1);                  // email
            u.nome = col_text(st, 2);                   // nome
            u.senha_hash = col_text(st, 3);             // senha_hash
            u.sexo = col_text(st, 4);                   // sexo
            u.peso = col_double_opt(st, 5);             // peso
            u.altura = col_int_opt(st, 6);              // altura
            u.idade = col_int_opt(st, 7);               // idade
            u.objetivo = col_text(st, 8);               // objetivo
            u.tmb = col_double_opt(st, 9);              // tmb
            return u;
        }
        if (rc != SQLITE_DONE) throw_db();
        return std::nullopt;
    }

    Database& db_;
};

class RefeicaoStore {
public:
    RefeicaoStore(Database& db, int usuario_id) : db_(db), uid_(usuario_id) {}

    std::vector<Refeicao> list_all() { return list_by_date(util::now_date()); }
    Macros totals() { return totals_by_date(util::now_date()); }

    std::vector<Refeicao> list_by_date(const string& data) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = R"SQL(
SELECT id, texto, proteinas, carboidratos, gorduras, calorias, horario
FROM refeicoes WHERE usuario_id = ? AND data = ? ORDER BY id
)SQL";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, uid_);
        bind_text(st, 2, data);
        std::vector<Refeicao> out;
        while (sqlite3_step(st) == SQLITE_ROW) out.push_back(row_to_refeicao(st));
        sqlite3_finalize(st);
        return out;
    }

    int count_by_date(const string& data) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = "SELECT COUNT(*) FROM refeicoes WHERE usuario_id = ? AND data = ?";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, uid_);
        bind_text(st, 2, data);
        int c = 0;
        if (sqlite3_step(st) == SQLITE_ROW) c = sqlite3_column_int(st, 0);
        sqlite3_finalize(st);
        return c;
    }

    Macros totals_by_date(const string& data) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = R"SQL(
SELECT COALESCE(SUM(proteinas),0.0), COALESCE(SUM(carboidratos),0.0),
       COALESCE(SUM(gorduras),0.0), COALESCE(SUM(calorias),0.0)
FROM refeicoes WHERE usuario_id = ? AND data = ?
)SQL";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, uid_);
        bind_text(st, 2, data);
        Macros m;
        if (sqlite3_step(st) == SQLITE_ROW) {
            m.proteinas = sqlite3_column_double(st, 0);
            m.carboidratos = sqlite3_column_double(st, 1);
            m.gorduras = sqlite3_column_double(st, 2);
            m.calorias = sqlite3_column_double(st, 3);
        }
        sqlite3_finalize(st);
        return m;
    }

    std::optional<Refeicao> get(int refeicao_id) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = R"SQL(
SELECT id, texto, proteinas, carboidratos, gorduras, calorias, horario
FROM refeicoes WHERE id = ? AND usuario_id = ?
)SQL";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, refeicao_id);
        sqlite3_bind_int(st, 2, uid_);
        std::optional<Refeicao> out;
        if (sqlite3_step(st) == SQLITE_ROW) out = row_to_refeicao(st);
        sqlite3_finalize(st);
        return out;
    }

    Refeicao add_from_text(string texto, const Macros& macros) {
        texto = util::trim(texto);
        if (texto.empty()) texto = "Refeição";
        string horario = util::now_time_hm();
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = R"SQL(
INSERT INTO refeicoes (usuario_id, data, texto, proteinas, carboidratos, gorduras, calorias, horario)
VALUES (?, ?, ?, ?, ?, ?, ?, ?)
)SQL";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, uid_);
        bind_text(st, 2, util::now_date());
        bind_text(st, 3, texto);
        sqlite3_bind_double(st, 4, macros.proteinas);
        sqlite3_bind_double(st, 5, macros.carboidratos);
        sqlite3_bind_double(st, 6, macros.gorduras);
        sqlite3_bind_double(st, 7, macros.calorias);
        bind_text(st, 8, horario);
        int rc = sqlite3_step(st);
        sqlite3_finalize(st);
        if (rc != SQLITE_DONE) throw_db();
        int id = static_cast<int>(sqlite3_last_insert_rowid(db_.raw()));
        return Refeicao{id, texto, macros.proteinas, macros.carboidratos, macros.gorduras, macros.calorias, horario};
    }

    bool update(int refeicao_id, string texto, const Macros& macros) {
        texto = util::trim(texto);
        if (texto.empty()) texto = "Refeição";
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = R"SQL(
UPDATE refeicoes
SET texto = ?, proteinas = ?, carboidratos = ?, gorduras = ?, calorias = ?
WHERE id = ? AND usuario_id = ?
)SQL";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        bind_text(st, 1, texto);
        sqlite3_bind_double(st, 2, macros.proteinas);
        sqlite3_bind_double(st, 3, macros.carboidratos);
        sqlite3_bind_double(st, 4, macros.gorduras);
        sqlite3_bind_double(st, 5, macros.calorias);
        sqlite3_bind_int(st, 6, refeicao_id);
        sqlite3_bind_int(st, 7, uid_);
        int rc = sqlite3_step(st);
        sqlite3_finalize(st);
        if (rc != SQLITE_DONE) throw_db();
        return sqlite3_changes(db_.raw()) > 0;
    }

    bool remove(int refeicao_id) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = "DELETE FROM refeicoes WHERE id = ? AND usuario_id = ?";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, refeicao_id);
        sqlite3_bind_int(st, 2, uid_);
        int rc = sqlite3_step(st);
        sqlite3_finalize(st);
        if (rc != SQLITE_DONE) throw_db();
        return sqlite3_changes(db_.raw()) > 0;
    }

    std::vector<RefeicaoExport> list_between(const string& inicio, const string& fim) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = R"SQL(
SELECT data, id, texto, proteinas, carboidratos, gorduras, calorias, horario
FROM refeicoes
WHERE usuario_id = ? AND data BETWEEN ? AND ?
ORDER BY data, id
)SQL";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, uid_);
        bind_text(st, 2, inicio);
        bind_text(st, 3, fim);
        std::vector<RefeicaoExport> out;
        while (sqlite3_step(st) == SQLITE_ROW) {
            Refeicao r{
                sqlite3_column_int(st, 1),
                col_text(st, 2),
                sqlite3_column_double(st, 3),
                sqlite3_column_double(st, 4),
                sqlite3_column_double(st, 5),
                sqlite3_column_double(st, 6),
                col_text(st, 7)
            };
            out.push_back(RefeicaoExport{col_text(st, 0), r});
        }
        sqlite3_finalize(st);
        return out;
    }


    Macros totals_between(const string& inicio, const string& fim) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = R"SQL(
SELECT COALESCE(SUM(proteinas),0.0), COALESCE(SUM(carboidratos),0.0),
       COALESCE(SUM(gorduras),0.0), COALESCE(SUM(calorias),0.0)
FROM refeicoes WHERE usuario_id = ? AND data BETWEEN ? AND ?
)SQL";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, uid_);
        bind_text(st, 2, inicio);
        bind_text(st, 3, fim);
        Macros m;
        if (sqlite3_step(st) == SQLITE_ROW) {
            m.proteinas = sqlite3_column_double(st, 0);
            m.carboidratos = sqlite3_column_double(st, 1);
            m.gorduras = sqlite3_column_double(st, 2);
            m.calorias = sqlite3_column_double(st, 3);
        }
        sqlite3_finalize(st);
        return m;
    }

private:
    void throw_db() { throw std::runtime_error(sqlite3_errmsg(db_.raw())); }
    static void bind_text(sqlite3_stmt* st, int idx, const string& v) { sqlite3_bind_text(st, idx, v.c_str(), -1, SQLITE_TRANSIENT); }
    static string col_text(sqlite3_stmt* st, int i) { const unsigned char* t = sqlite3_column_text(st, i); return t ? reinterpret_cast<const char*>(t) : ""; }
    static Refeicao row_to_refeicao(sqlite3_stmt* st) {
        return Refeicao{
            sqlite3_column_int(st, 0), col_text(st, 1), sqlite3_column_double(st, 2),
            sqlite3_column_double(st, 3), sqlite3_column_double(st, 4), sqlite3_column_double(st, 5),
            col_text(st, 6)
        };
    }

    Database& db_;
    int uid_;
};

class MetaStore {
public:
    MetaStore(Database& db, int usuario_id) : db_(db), uid_(usuario_id) {}

    MetasDiarias get() {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = "SELECT proteinas, carboidratos, gorduras, calorias FROM metas_diarias WHERE usuario_id = ?";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, uid_);
        MetasDiarias m;
        if (sqlite3_step(st) == SQLITE_ROW) {
            m.proteinas = sqlite3_column_double(st, 0);
            m.carboidratos = sqlite3_column_double(st, 1);
            m.gorduras = sqlite3_column_double(st, 2);
            m.calorias = sqlite3_column_double(st, 3);
        }
        sqlite3_finalize(st);
        return m;
    }

    void save(const MetasDiarias& m) {
        std::lock_guard<std::mutex> lock(db_.mutex());
        sqlite3_stmt* st = nullptr;
        const char* sql = R"SQL(
INSERT INTO metas_diarias (usuario_id, proteinas, carboidratos, gorduras, calorias, atualizado_em)
VALUES (?, ?, ?, ?, ?, strftime('%Y-%m-%dT%H:%M:%S', 'now', 'localtime'))
ON CONFLICT(usuario_id) DO UPDATE SET
    proteinas = excluded.proteinas,
    carboidratos = excluded.carboidratos,
    gorduras = excluded.gorduras,
    calorias = excluded.calorias,
    atualizado_em = excluded.atualizado_em
)SQL";
        if (sqlite3_prepare_v2(db_.raw(), sql, -1, &st, nullptr) != SQLITE_OK) throw_db();
        sqlite3_bind_int(st, 1, uid_);
        sqlite3_bind_double(st, 2, m.proteinas);
        sqlite3_bind_double(st, 3, m.carboidratos);
        sqlite3_bind_double(st, 4, m.gorduras);
        sqlite3_bind_double(st, 5, m.calorias);
        int rc = sqlite3_step(st);
        sqlite3_finalize(st);
        if (rc != SQLITE_DONE) throw_db();
    }

private:
    void throw_db() { throw std::runtime_error(sqlite3_errmsg(db_.raw())); }
    Database& db_;
    int uid_;
};

namespace mini_json {

std::optional<string> find_string_value(const string& json, const string& key) {
    string needle = "\"" + key + "\"";
    size_t p = json.find(needle);
    if (p == string::npos) return std::nullopt;
    p = json.find(':', p + needle.size());
    if (p == string::npos) return std::nullopt;
    p = json.find('"', p + 1);
    if (p == string::npos) return std::nullopt;
    string out;
    bool esc = false;
    for (size_t i = p + 1; i < json.size(); ++i) {
        char c = json[i];
        if (esc) {
            switch (c) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    if (i + 4 < json.size()) {
                        string h = json.substr(i + 1, 4);
                        char* end = nullptr;
                        long code = std::strtol(h.c_str(), &end, 16);
                        if (end && *end == 0 && code < 128) out += static_cast<char>(code);
                        // Para Unicode não-ASCII, mantemos o escape original como fallback seguro.
                        else out += "\\u" + h;
                        i += 4;
                    }
                    break;
                }
                default: out += c; break;
            }
            esc = false;
        } else if (c == '\\') esc = true;
        else if (c == '"') return out;
        else out += c;
    }
    return std::nullopt;
}

std::optional<double> find_number(const string& json, const string& key) {
    string needle = "\"" + key + "\"";
    size_t p = json.find(needle);
    if (p == string::npos) return std::nullopt;
    p = json.find(':', p + needle.size());
    if (p == string::npos) return std::nullopt;
    ++p;
    while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
    size_t e = p;
    while (e < json.size() && (std::isdigit(static_cast<unsigned char>(json[e])) || json[e] == '-' || json[e] == '+' || json[e] == '.' || json[e] == 'e' || json[e] == 'E')) ++e;
    if (e == p) return std::nullopt;
    try { return std::stod(json.substr(p, e - p)); } catch (...) { return std::nullopt; }
}

std::vector<string> find_string_array(const string& json, const string& key) {
    std::vector<string> out;
    string needle = "\"" + key + "\"";
    size_t p = json.find(needle);
    if (p == string::npos) return out;
    p = json.find('[', p + needle.size());
    if (p == string::npos) return out;
    size_t i = p + 1;
    while (i < json.size()) {
        while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i;
        if (i >= json.size() || json[i] == ']') break;
        if (json[i] != '"') { ++i; continue; }
        string tmp = "{\"x\":";
        size_t start = i;
        bool esc = false;
        ++i;
        for (; i < json.size(); ++i) {
            if (esc) esc = false;
            else if (json[i] == '\\') esc = true;
            else if (json[i] == '"') { ++i; break; }
        }
        tmp += json.substr(start, i - start) + "}";
        auto val = find_string_value(tmp, "x");
        if (val) out.push_back(*val);
        while (i < json.size() && json[i] != ',' && json[i] != ']') ++i;
        if (i < json.size() && json[i] == ',') ++i;
    }
    return out;
}

} // namespace mini_json

class NutricaoAIService {
public:
    explicit NutricaoAIService(string api_key, string model = "gemini-2.5-flash")
        : api_key_(std::move(api_key)), model_(std::move(model)) {}

    bool enabled() const { return !api_key_.empty(); }

    Macros estimate_macros(const string& meal_description) {
        if (!enabled()) return local_estimate(meal_description);

        try {
            string prompt = "Estime os valores nutricionais da refeição abaixo. Use valores aproximados e responda apenas no JSON solicitado. Refeição: " + meal_description;
            string schema = R"JSON({"type":"OBJECT","properties":{"proteinas":{"type":"NUMBER"},"carboidratos":{"type":"NUMBER"},"gorduras":{"type":"NUMBER"},"calorias":{"type":"NUMBER"}},"required":["proteinas","carboidratos","gorduras","calorias"]})JSON";
            string text = call_gemini(prompt, schema);
            return Macros{
                mini_json::find_number(text, "proteinas").value_or(0.0),
                mini_json::find_number(text, "carboidratos").value_or(0.0),
                mini_json::find_number(text, "gorduras").value_or(0.0),
                mini_json::find_number(text, "calorias").value_or(0.0)
            };
        } catch (...) {
            return local_estimate(meal_description);
        }
    }

    SugestaoRefeicao generate_suggestion(const string& user_request) {
        if (!enabled()) throw std::runtime_error("Chave do Gemini não configurada.");

        string prompt = "Monte uma sugestão de refeição simples, realista e fácil de registrar no EasyTracker para este pedido: " + user_request +
            ". Responda em português do Brasil. Use alimentos comuns, quantidades claras em gramas, unidades ou ml. Evite itens vagos. Inclua nome, ingredientes, quantidades e uma estimativa de proteínas, carboidratos, gorduras e calorias.";
        string schema = R"JSON({"type":"OBJECT","properties":{"nome":{"type":"STRING"},"ingredientes":{"type":"ARRAY","items":{"type":"STRING"}},"quantidades":{"type":"ARRAY","items":{"type":"STRING"}},"proteinas":{"type":"NUMBER"},"carboidratos":{"type":"NUMBER"},"gorduras":{"type":"NUMBER"},"calorias":{"type":"NUMBER"}},"required":["nome","ingredientes","quantidades","proteinas","carboidratos","gorduras","calorias"]})JSON";
        string text = call_gemini(prompt, schema);
        SugestaoRefeicao s;
        s.nome = mini_json::find_string_value(text, "nome").value_or("Sugestão de refeição");
        s.ingredientes = mini_json::find_string_array(text, "ingredientes");
        s.quantidades = mini_json::find_string_array(text, "quantidades");
        s.macros.proteinas = mini_json::find_number(text, "proteinas").value_or(0.0);
        s.macros.carboidratos = mini_json::find_number(text, "carboidratos").value_or(0.0);
        s.macros.gorduras = mini_json::find_number(text, "gorduras").value_or(0.0);
        s.macros.calorias = mini_json::find_number(text, "calorias").value_or(0.0);
        if (s.ingredientes.empty()) throw std::runtime_error("O Gemini não retornou ingredientes utilizáveis.");
        return s;
    }

    std::vector<string> unrecognized_items(const string& meal_description) {
        std::vector<string> items = split_meal_items(meal_description);
        if (items.empty()) items.push_back(normalize_food_text(meal_description));

        std::vector<string> unknown;
        for (const string& item : items) {
            string clean = util::trim(item);
            if (clean.empty()) continue;
            if (clean == "grelhado" || clean == "grelhada" || clean == "cozido" || clean == "cozida" ||
                clean == "assado" || clean == "assada" || clean == "frito" || clean == "frita" ||
                clean == "ao molho" || clean == "com molho") continue;

            bool matched_item = best_food_rule_for_item(clean) != nullptr;

            if (!matched_item &&
                (clean.find("legume") != string::npos || clean.find("verdura") != string::npos || clean.find("vegetal") != string::npos)) {
                matched_item = true;
            }

            if (!matched_item) unknown.push_back(clean);
        }

        return unknown;
    }


private:
    static string normalize_food_text(string s) {
        s = util::lower(s);
        util::replace_all(s, "á", "a");
        util::replace_all(s, "à", "a");
        util::replace_all(s, "â", "a");
        util::replace_all(s, "ã", "a");
        util::replace_all(s, "é", "e");
        util::replace_all(s, "ê", "e");
        util::replace_all(s, "í", "i");
        util::replace_all(s, "ó", "o");
        util::replace_all(s, "ô", "o");
        util::replace_all(s, "õ", "o");
        util::replace_all(s, "ú", "u");
        util::replace_all(s, "ç", "c");
        return s;
    }

    static bool has_any(const string& text, std::initializer_list<const char*> words) {
        string t = normalize_food_text(text);
        for (const char* w : words) {
            if (t.find(w) != string::npos) return true;
        }
        return false;
    }

    static std::vector<string> split_meal_items(string text) {
        text = normalize_food_text(text);
        util::replace_all(text, ";", ",");
        util::replace_all(text, " + ", ",");
        util::replace_all(text, " e uma ", ", uma ");
        util::replace_all(text, " e um ", ", um ");
        util::replace_all(text, " e ", ",");

        std::vector<string> items;
        size_t pos = 0;
        while (pos <= text.size()) {
            size_t comma = text.find(',', pos);
            string part = util::trim(text.substr(pos, comma == string::npos ? string::npos : comma - pos));
            if (!part.empty()) items.push_back(part);
            if (comma == string::npos) break;
            pos = comma + 1;
        }
        return items;
    }

    static double extract_grams(const string& item, double default_grams) {
        // Aceita textos como "200g", "200 g", "0,2 kg" ou "0.2kg".
        static const std::regex qty_re(R"((\d+(?:[\.,]\d+)?)\s*(kg|quilo|quilos|g|gr|grama|gramas)\b)");
        std::smatch match;
        if (std::regex_search(item, match, qty_re)) {
            string number = match[1].str();
            std::replace(number.begin(), number.end(), ',', '.');
            double value = std::stod(number);
            string unit = match[2].str();
            if (unit == "kg" || unit == "quilo" || unit == "quilos") return value * 1000.0;
            return value;
        }
        return default_grams;
    }

    static double extract_count_value(const string& item) {
        // Usa números sem unidade para porções: "2 ovos", "3 bananas", "1 bife".
        // Quantidades absurdamente altas são ignoradas para evitar interpretar "200 arroz" como 200 porções.
        static const std::regex number_re(R"(\b(\d{1,2})(?:\s*(unidades|unidade|un|fatias|fatia|pedacos|pedaco|porcoes|porcao|bifes|files|ovos|copos|copo|colheres|colher|conchas|concha))?\b)");
        std::smatch match;
        if (std::regex_search(item, match, number_re)) {
            double value = std::stod(match[1].str());
            if (value >= 1.0 && value <= 20.0) return value;
        }
        if (item.find("meia ") != string::npos || item.find("meio ") != string::npos || item.find("metade") != string::npos) return 0.5;
        return 1.0;
    }

    static bool food_in(const string& food_name, std::initializer_list<const char*> names) {
        for (const char* n : names) {
            if (food_name == n) return true;
        }
        return false;
    }

    static double default_grams_for_item(const string& item, const string& food_name, double default_grams) {
        double count = extract_count_value(item);

        // Porções comuns de cozinha. Isso deixa frases como "2 fatias de queijo" ou
        // "1 colher de azeite" mais próximas do uso real.
        if (item.find("colher") != string::npos) {
            if (food_in(food_name, {"azeite", "oleo", "manteiga", "margarina", "maionese", "mel", "acucar"})) return count * 13.0;
            return count * 20.0;
        }
        if (item.find("concha") != string::npos) {
            if (food_in(food_name, {"feijao", "lentilha", "grao_de_bico", "ervilha", "sopa"})) return count * 100.0;
        }
        if (item.find("fatia") != string::npos) {
            if (food_in(food_name, {"pao", "pao_integral"})) return count * 25.0;
            if (food_in(food_name, {"queijo", "mussarela", "presunto"})) return count * 30.0;
        }
        if (item.find("copo") != string::npos || item.find("xicara") != string::npos) {
            if (food_in(food_name, {"leite", "suco", "vitamina"})) return count * 200.0;
            if (food_in(food_name, {"arroz", "macarrao", "aveia"})) return count * 160.0;
        }
        if (item.find("prato") != string::npos) {
            if (food_in(food_name, {"arroz", "macarrao", "massa", "salada"})) return count * 200.0;
            return count * 250.0;
        }

        // Tamanhos escritos por extenso.
        double size_factor = 1.0;
        if (item.find("pequena") != string::npos || item.find("pequeno") != string::npos) size_factor = 0.7;
        if (item.find("media") != string::npos || item.find("medio") != string::npos) size_factor = 1.0;
        if (item.find("grande") != string::npos) size_factor = 1.4;

        if (food_name == "ovo") {
            // Um ovo médio tem perto de 50 g.
            static const std::regex ovos_re(R"((\d+)\s*(ovos|ovo)\b)");
            std::smatch match;
            if (std::regex_search(item, match, ovos_re)) return std::stod(match[1].str()) * 50.0;
            return count * 50.0 * size_factor;
        }

        if (food_name.find("banana") != string::npos || food_name.find("maca") != string::npos ||
            food_name.find("laranja") != string::npos || food_name.find("mamao") != string::npos ||
            food_name.find("manga") != string::npos || food_name.find("pera") != string::npos ||
            food_name.find("abacate") != string::npos) {
            return count * default_grams * size_factor;
        }

        if (food_name.find("chuleta") != string::npos || food_name.find("bife") != string::npos ||
            food_name.find("carne") != string::npos || food_name.find("frango") != string::npos ||
            food_name.find("peixe") != string::npos || food_name.find("suino") != string::npos ||
            food_name.find("linguica") != string::npos || food_name.find("hamburguer") != string::npos ||
            food_name.find("tilapia") != string::npos || food_name.find("salm") != string::npos ||
            food_name.find("atum") != string::npos || food_name.find("pescada") != string::npos) {
            return count * default_grams * size_factor;
        }

        return count * default_grams;
    }

    static void add_by_grams(Macros& total, const Macros& per_100g, double grams) {
        double factor = grams / 100.0;
        total.proteinas += per_100g.proteinas * factor;
        total.carboidratos += per_100g.carboidratos * factor;
        total.gorduras += per_100g.gorduras * factor;
        total.calorias += per_100g.calorias * factor;
    }

    static bool add_food_if_found(Macros& total,
                                  const string& item,
                                  const string& food_name,
                                  const std::vector<const char*>& aliases,
                                  const Macros& per_100g,
                                  double default_grams) {
        for (const char* alias : aliases) {
            if (item.find(alias) != string::npos) {
                double grams = extract_grams(item, default_grams_for_item(item, food_name, default_grams));
                add_by_grams(total, per_100g, grams);
                return true;
            }
        }
        return false;
    }

    struct FoodRule {
        string name;
        std::vector<const char*> aliases;
        Macros per_100g;
        double default_grams;
    };

    static const std::vector<FoodRule>& food_rules() {
        static const std::vector<FoodRule> rules = {
            // Arroz, feijão, grãos e leguminosas cozidas
            {"arroz branco cozido", {"arroz", "arroz branco", "arroz cozido"}, {2.7, 28.0, 0.3, 130.0}, 150.0},
            {"arroz integral cozido", {"arroz integral", "integral"}, {2.6, 25.8, 1.0, 124.0}, 150.0},
            {"arroz parboilizado cozido", {"arroz parboilizado", "parboilizado"}, {2.9, 25.6, 0.4, 123.0}, 150.0},
            {"risoto simples", {"risoto"}, {4.0, 23.0, 4.5, 150.0}, 220.0},
            {"feijao cozido", {"feijao", "feijao preto", "feijao carioca", "feijao vermelho"}, {4.8, 13.6, 0.5, 76.0}, 120.0},
            {"lentilha cozida", {"lentilha"}, {9.0, 20.1, 0.4, 116.0}, 120.0},
            {"grao-de-bico cozido", {"grao de bico", "grao-de-bico", "grão de bico", "grão-de-bico"}, {8.9, 27.4, 2.6, 164.0}, 120.0},
            {"ervilha cozida", {"ervilha"}, {5.4, 14.5, 0.4, 81.0}, 100.0},
            {"soja cozida", {"soja"}, {16.6, 9.9, 9.0, 173.0}, 100.0},
            {"quinoa cozida", {"quinoa"}, {4.4, 21.3, 1.9, 120.0}, 120.0},
            {"cuscuz de milho", {"cuscuz", "cuscuz de milho"}, {2.2, 25.3, 0.7, 112.0}, 150.0},
            {"polenta cozida", {"polenta", "angu"}, {1.6, 17.0, 0.2, 75.0}, 180.0},

            // Massas, tubérculos, farinhas e pães
            {"macarrao cozido", {"macarrao", "massa", "espaguete", "penne", "parafuso", "talharim"}, {5.8, 30.9, 0.9, 158.0}, 180.0},
            {"lasanha", {"lasanha"}, {8.0, 17.0, 9.0, 180.0}, 250.0},
            {"nhoque", {"nhoque", "gnocchi"}, {3.0, 32.0, 1.0, 150.0}, 200.0},
            {"batata inglesa cozida", {"batata", "batata inglesa", "batata cozida"}, {1.9, 20.1, 0.1, 86.0}, 150.0},
            {"batata doce cozida", {"batata doce", "batata-doce"}, {1.6, 20.1, 0.1, 86.0}, 150.0},
            {"mandioca cozida", {"mandioca", "aipim", "macaxeira"}, {1.4, 30.1, 0.3, 125.0}, 150.0},
            {"inhame cozido", {"inhame"}, {1.5, 23.0, 0.2, 97.0}, 130.0},
            {"cará cozido", {"cara", "cará"}, {1.5, 27.0, 0.2, 115.0}, 130.0},
            {"tapioca", {"tapioca", "beiju"}, {0.0, 43.0, 0.0, 170.0}, 80.0},
            {"farofa", {"farofa"}, {2.0, 45.0, 9.0, 260.0}, 50.0},
            {"farinha de mandioca", {"farinha de mandioca"}, {1.6, 87.0, 0.3, 365.0}, 30.0},
            {"aveia", {"aveia", "farelo de aveia"}, {13.9, 66.6, 8.5, 394.0}, 40.0},
            {"granola", {"granola"}, {8.0, 64.0, 12.0, 410.0}, 40.0},
            {"pão francês", {"pao frances", "pão francês", "cacetinho", "paozinho", "pãozinho"}, {8.0, 58.0, 3.1, 300.0}, 50.0},
            {"pao integral", {"pao integral", "pão integral"}, {9.0, 45.0, 4.5, 250.0}, 50.0},
            {"pao de forma", {"pao de forma", "pão de forma"}, {8.0, 49.0, 3.0, 260.0}, 50.0},
            {"pao de queijo", {"pao de queijo", "pão de queijo"}, {7.0, 40.0, 18.0, 340.0}, 60.0},
            {"torrada", {"torrada"}, {10.0, 73.0, 4.0, 390.0}, 30.0},
            {"bolacha agua e sal", {"bolacha agua e sal", "biscoito agua e sal", "cream cracker"}, {9.0, 70.0, 12.0, 430.0}, 30.0},
            {"bolacha recheada", {"bolacha recheada", "biscoito recheado"}, {5.0, 70.0, 21.0, 490.0}, 30.0},

            // Carnes bovinas
            {"bife bovino grelhado", {"bife", "bife bovino", "carne bovina", "carne vermelha"}, {26.0, 0.0, 10.0, 200.0}, 150.0},
            {"chuleta", {"chuleta"}, {25.0, 0.0, 18.0, 260.0}, 180.0},
            {"picanha", {"picanha"}, {25.0, 0.0, 20.0, 285.0}, 160.0},
            {"costela bovina", {"costela", "costela bovina"}, {23.0, 0.0, 25.0, 320.0}, 180.0},
            {"cupim", {"cupim"}, {22.0, 0.0, 24.0, 305.0}, 160.0},
            {"file mignon", {"file mignon", "filé mignon"}, {27.0, 0.0, 8.0, 180.0}, 150.0},
            {"contrafile", {"contrafile", "contra file", "contrafilé", "contra filé"}, {26.0, 0.0, 12.0, 215.0}, 150.0},
            {"alcatra", {"alcatra"}, {26.0, 0.0, 9.0, 190.0}, 150.0},
            {"patinho", {"patinho"}, {27.0, 0.0, 7.0, 170.0}, 150.0},
            {"coxao mole", {"coxao mole", "coxão mole"}, {27.0, 0.0, 8.0, 180.0}, 150.0},
            {"coxao duro", {"coxao duro", "coxão duro"}, {27.0, 0.0, 8.0, 185.0}, 150.0},
            {"maminha", {"maminha"}, {25.0, 0.0, 14.0, 230.0}, 150.0},
            {"fraldinha", {"fraldinha"}, {25.0, 0.0, 16.0, 250.0}, 150.0},
            {"acem", {"acem", "acém"}, {25.0, 0.0, 16.0, 240.0}, 150.0},
            {"musculo bovino", {"musculo", "músculo"}, {28.0, 0.0, 5.0, 160.0}, 150.0},
            {"carne moida", {"carne moida", "carne moída"}, {25.0, 0.0, 15.0, 240.0}, 150.0},
            {"hamburguer bovino", {"hamburguer", "hambúrguer", "hamburguer bovino"}, {17.0, 4.0, 16.0, 230.0}, 100.0},

            // Aves
            {"peito de frango grelhado", {"frango", "peito de frango", "frango grelhado"}, {31.0, 0.0, 3.6, 165.0}, 150.0},
            {"coxa de frango", {"coxa de frango", "coxa"}, {25.0, 0.0, 9.0, 180.0}, 150.0},
            {"sobrecoxa de frango", {"sobrecoxa", "sobrecoxa de frango"}, {24.0, 0.0, 11.0, 200.0}, 150.0},
            {"asa de frango", {"asa", "asa de frango", "asinha"}, {23.0, 0.0, 15.0, 230.0}, 120.0},
            {"frango empanado", {"frango empanado", "nuggets", "nugget"}, {15.0, 18.0, 14.0, 260.0}, 120.0},
            {"peru", {"peru", "peito de peru"}, {24.0, 2.0, 2.0, 125.0}, 80.0},

            // Suínos, embutidos e frios
            {"lombo suino", {"lombo", "lombo suino", "lombo suíno"}, {27.0, 0.0, 8.0, 180.0}, 150.0},
            {"pernil suino", {"pernil", "pernil suino", "pernil suíno"}, {25.0, 0.0, 13.0, 220.0}, 150.0},
            {"bisteca suina", {"bisteca", "bisteca suina", "bisteca suína"}, {24.0, 0.0, 16.0, 245.0}, 150.0},
            {"costelinha suina", {"costelinha", "costela suina", "costela suína"}, {23.0, 0.0, 22.0, 295.0}, 160.0},
            {"linguica", {"linguica", "linguiça"}, {16.0, 2.0, 25.0, 300.0}, 100.0},
            {"salsicha", {"salsicha", "hot dog"}, {12.0, 2.0, 20.0, 230.0}, 50.0},
            {"bacon", {"bacon"}, {14.0, 1.0, 42.0, 450.0}, 30.0},
            {"presunto", {"presunto"}, {18.0, 2.0, 5.0, 120.0}, 50.0},
            {"mortadela", {"mortadela"}, {12.0, 4.0, 22.0, 260.0}, 50.0},
            {"salame", {"salame"}, {22.0, 2.0, 32.0, 380.0}, 40.0},

            // Peixes e frutos do mar
            {"salmão", {"salmao", "salmão"}, {25.0, 0.0, 13.0, 208.0}, 150.0},
            {"atum", {"atum"}, {26.0, 0.0, 1.0, 120.0}, 120.0},
            {"sardinha", {"sardinha"}, {25.0, 0.0, 11.0, 208.0}, 100.0},
            {"tilapia", {"tilapia", "tilápia"}, {26.0, 0.0, 2.7, 130.0}, 150.0},
            {"merluza", {"merluza"}, {18.0, 0.0, 2.0, 90.0}, 150.0},
            {"pescada", {"pescada"}, {21.0, 0.0, 1.5, 100.0}, 150.0},
            {"bacalhau", {"bacalhau"}, {24.0, 0.0, 1.0, 110.0}, 120.0},
            {"camarão", {"camarao", "camarão"}, {24.0, 0.2, 0.3, 99.0}, 120.0},
            {"lula", {"lula"}, {16.0, 3.0, 1.5, 92.0}, 120.0},

            // Ovos, leite e derivados
            {"ovo", {"ovo", "ovos"}, {13.0, 1.1, 10.0, 155.0}, 50.0},
            {"clara de ovo", {"clara", "clara de ovo", "claras"}, {11.0, 0.7, 0.2, 52.0}, 100.0},
            {"gema de ovo", {"gema", "gema de ovo"}, {16.0, 3.6, 27.0, 322.0}, 20.0},
            {"leite integral", {"leite", "leite integral"}, {3.2, 4.7, 3.3, 61.0}, 200.0},
            {"leite desnatado", {"leite desnatado"}, {3.4, 5.0, 0.1, 34.0}, 200.0},
            {"leite semidesnatado", {"leite semi", "leite semidesnatado"}, {3.3, 4.8, 1.5, 47.0}, 200.0},
            {"iogurte natural", {"iogurte", "iogurte natural"}, {4.0, 5.0, 3.0, 60.0}, 170.0},
            {"iogurte grego", {"iogurte grego"}, {8.0, 4.0, 4.0, 90.0}, 120.0},
            {"queijo minas", {"queijo minas", "minas"}, {18.0, 3.0, 20.0, 260.0}, 40.0},
            {"mucarela", {"mucarela", "muçarela", "mussarela"}, {22.0, 3.0, 22.0, 300.0}, 40.0},
            {"queijo prato", {"queijo prato"}, {22.0, 2.0, 27.0, 350.0}, 40.0},
            {"parmesao", {"parmesao", "parmesão"}, {35.0, 4.0, 26.0, 390.0}, 20.0},
            {"ricota", {"ricota"}, {11.0, 3.0, 8.0, 140.0}, 60.0},
            {"requeijao", {"requeijao", "requeijão"}, {8.0, 5.0, 20.0, 230.0}, 30.0},
            {"cream cheese", {"cream cheese"}, {6.0, 5.0, 34.0, 350.0}, 30.0},

            // Verduras, legumes e hortaliças
            {"salada", {"salada"}, {1.5, 4.0, 0.2, 25.0}, 80.0},
            {"alface", {"alface"}, {1.4, 2.9, 0.2, 15.0}, 50.0},
            {"rucula", {"rucula", "rúcula"}, {2.6, 3.7, 0.7, 25.0}, 50.0},
            {"agriao", {"agriao", "agrião"}, {2.3, 1.3, 0.1, 17.0}, 50.0},
            {"couve", {"couve"}, {2.9, 4.3, 0.5, 32.0}, 80.0},
            {"espinafre", {"espinafre"}, {2.9, 3.6, 0.4, 23.0}, 80.0},
            {"brocolis", {"brocolis", "brócolis"}, {2.8, 7.0, 0.4, 35.0}, 100.0},
            {"couve flor", {"couve flor", "couve-flor"}, {1.9, 5.0, 0.3, 25.0}, 100.0},
            {"repolho", {"repolho"}, {1.3, 6.0, 0.1, 25.0}, 80.0},
            {"tomate", {"tomate"}, {0.9, 3.9, 0.2, 18.0}, 80.0},
            {"cenoura", {"cenoura"}, {0.9, 9.6, 0.2, 41.0}, 80.0},
            {"beterraba", {"beterraba"}, {1.6, 10.0, 0.2, 43.0}, 80.0},
            {"abobrinha", {"abobrinha"}, {1.2, 3.1, 0.3, 17.0}, 100.0},
            {"berinjela", {"berinjela"}, {1.0, 6.0, 0.2, 25.0}, 100.0},
            {"pepino", {"pepino"}, {0.7, 3.6, 0.1, 16.0}, 80.0},
            {"cebola", {"cebola"}, {1.1, 9.3, 0.1, 40.0}, 40.0},
            {"pimentao", {"pimentao", "pimentão"}, {1.0, 6.0, 0.3, 27.0}, 50.0},
            {"chuchu", {"chuchu"}, {0.8, 4.5, 0.1, 19.0}, 100.0},
            {"abobora", {"abobora", "abóbora"}, {1.0, 6.5, 0.1, 26.0}, 120.0},
            {"vagem", {"vagem"}, {1.8, 7.0, 0.2, 31.0}, 80.0},
            {"quiabo", {"quiabo"}, {1.9, 7.5, 0.2, 33.0}, 80.0},
            {"alho", {"alho"}, {6.4, 33.0, 0.5, 149.0}, 5.0},
            {"jilo", {"jilo", "jiló"}, {1.4, 6.0, 0.2, 27.0}, 80.0},
            {"cogumelo", {"cogumelo", "champignon", "shimeji", "shitake", "shiitake"}, {3.1, 3.3, 0.3, 22.0}, 80.0},
            {"palmito", {"palmito"}, {2.5, 4.0, 0.6, 30.0}, 80.0},
            {"milho verde", {"milho", "milho verde"}, {3.4, 19.0, 1.2, 96.0}, 100.0},
            {"ervas", {"salsa", "cebolinha", "coentro", "manjericao", "manjericão"}, {3.0, 6.0, 0.5, 35.0}, 10.0},

            // Frutas
            {"banana", {"banana"}, {1.1, 22.8, 0.3, 89.0}, 90.0},
            {"maca", {"maca", "maçã"}, {0.3, 13.8, 0.2, 52.0}, 130.0},
            {"laranja", {"laranja"}, {0.9, 11.8, 0.1, 47.0}, 130.0},
            {"mamao", {"mamao", "mamão"}, {0.5, 10.8, 0.3, 43.0}, 150.0},
            {"manga", {"manga"}, {0.8, 15.0, 0.4, 60.0}, 130.0},
            {"pera", {"pera"}, {0.4, 15.0, 0.1, 57.0}, 130.0},
            {"uva", {"uva"}, {0.7, 18.0, 0.2, 69.0}, 100.0},
            {"morango", {"morango"}, {0.7, 7.7, 0.3, 32.0}, 100.0},
            {"abacate", {"abacate"}, {2.0, 8.5, 15.0, 160.0}, 100.0},
            {"melancia", {"melancia"}, {0.6, 7.6, 0.2, 30.0}, 150.0},
            {"abacaxi", {"abacaxi"}, {0.5, 13.0, 0.1, 50.0}, 100.0},
            {"tangerina", {"tangerina", "bergamota", "mexerica"}, {0.8, 13.0, 0.3, 53.0}, 130.0},
            {"kiwi", {"kiwi"}, {1.1, 15.0, 0.5, 61.0}, 80.0},
            {"pessego", {"pessego", "pêssego"}, {0.9, 10.0, 0.3, 39.0}, 100.0},
            {"ameixa", {"ameixa"}, {0.7, 11.0, 0.3, 46.0}, 80.0},
            {"goiaba", {"goiaba"}, {2.6, 14.0, 1.0, 68.0}, 100.0},
            {"maracuja", {"maracuja", "maracujá"}, {2.2, 23.0, 0.7, 97.0}, 80.0},
            {"limao", {"limao", "limão"}, {1.1, 9.0, 0.3, 29.0}, 50.0},
            {"coco", {"coco", "coco fresco"}, {3.3, 15.0, 33.0, 354.0}, 50.0},
            {"caqui", {"caqui"}, {0.6, 18.6, 0.2, 70.0}, 120.0},

            // Bebidas e líquidos
            {"cafe sem acucar", {"cafe", "café"}, {0.1, 0.0, 0.0, 2.0}, 150.0},
            {"suco natural", {"suco", "suco natural"}, {0.5, 11.0, 0.1, 45.0}, 200.0},
            {"suco de uva", {"suco de uva"}, {0.3, 15.0, 0.1, 60.0}, 200.0},
            {"suco de laranja", {"suco de laranja"}, {0.7, 10.0, 0.2, 45.0}, 200.0},
            {"refrigerante", {"refrigerante", "refri", "coca", "guarana", "guaraná"}, {0.0, 10.5, 0.0, 42.0}, 350.0},
            {"agua de coco", {"agua de coco", "água de coco"}, {0.7, 4.0, 0.2, 20.0}, 200.0},
            {"vitamina de fruta", {"vitamina", "vitamina de banana", "vitamina de fruta"}, {3.0, 20.0, 2.0, 110.0}, 300.0},

            // Pratos prontos brasileiros e refeições comuns
            {"arroz com feijao", {"arroz com feijao", "arroz e feijao", "arroz com feijão", "arroz e feijão"}, {4.0, 22.0, 0.5, 110.0}, 250.0},
            {"strogonoff", {"strogonoff", "estrogonofe"}, {10.0, 9.0, 8.0, 150.0}, 250.0},
            {"feijoada", {"feijoada"}, {9.0, 12.0, 12.0, 200.0}, 300.0},
            {"carreteiro", {"carreteiro", "arroz carreteiro"}, {9.0, 28.0, 6.0, 200.0}, 250.0},
            {"yakisoba", {"yakisoba"}, {7.0, 22.0, 6.0, 170.0}, 250.0},
            {"sopa", {"sopa", "caldo"}, {4.0, 10.0, 2.0, 75.0}, 300.0},
            {"omelete", {"omelete"}, {12.0, 2.0, 11.0, 160.0}, 150.0},
            {"panqueca", {"panqueca"}, {7.0, 22.0, 8.0, 190.0}, 180.0},
            {"sanduiche", {"sanduiche", "sanduíche", "sanduba"}, {10.0, 28.0, 9.0, 230.0}, 180.0},
            {"pizza", {"pizza"}, {11.0, 33.0, 10.0, 270.0}, 120.0},
            {"pastel", {"pastel"}, {8.0, 30.0, 18.0, 320.0}, 120.0},
            {"coxinha", {"coxinha"}, {8.0, 30.0, 15.0, 290.0}, 100.0},
            {"kibe", {"kibe", "quibe"}, {12.0, 20.0, 10.0, 230.0}, 100.0},
            {"empada", {"empada", "empadinha"}, {7.0, 25.0, 18.0, 300.0}, 100.0},
            {"esfiha", {"esfiha", "esfirra"}, {10.0, 28.0, 9.0, 230.0}, 100.0},
            {"sushi", {"sushi"}, {7.0, 30.0, 2.0, 165.0}, 150.0},
            {"temaki", {"temaki"}, {9.0, 28.0, 4.0, 190.0}, 150.0},

            // Vegetarianos, suplementos e extras
            {"tofu", {"tofu"}, {8.0, 2.0, 4.8, 76.0}, 120.0},
            {"proteina de soja", {"proteina de soja", "pts", "pvt"}, {50.0, 30.0, 1.0, 330.0}, 50.0},
            {"chia", {"chia"}, {17.0, 42.0, 31.0, 486.0}, 15.0},
            {"linhaca", {"linhaca", "linhaça"}, {18.0, 29.0, 42.0, 534.0}, 15.0},
            {"gergelim", {"gergelim"}, {18.0, 23.0, 50.0, 573.0}, 10.0},
            {"amendoim", {"amendoim"}, {26.0, 16.0, 49.0, 567.0}, 30.0},
            {"castanha", {"castanha", "castanha de caju", "castanha do para", "castanha-do-para"}, {15.0, 20.0, 50.0, 570.0}, 30.0},
            {"nozes", {"nozes"}, {15.0, 14.0, 65.0, 654.0}, 25.0},
            {"amendoas", {"amendoas", "amêndoas"}, {21.0, 22.0, 50.0, 579.0}, 25.0},
            {"azeite", {"azeite", "azeite de oliva"}, {0.0, 0.0, 100.0, 884.0}, 10.0},
            {"oleo", {"oleo", "óleo", "oleo de soja"}, {0.0, 0.0, 100.0, 884.0}, 10.0},
            {"manteiga", {"manteiga"}, {1.0, 0.1, 81.0, 717.0}, 10.0},
            {"margarina", {"margarina"}, {0.5, 0.5, 80.0, 720.0}, 10.0},
            {"maionese", {"maionese"}, {1.0, 1.0, 75.0, 680.0}, 15.0},
            {"acucar", {"acucar", "açúcar"}, {0.0, 100.0, 0.0, 387.0}, 10.0},
            {"mel", {"mel"}, {0.3, 82.0, 0.0, 304.0}, 15.0},
            {"chocolate", {"chocolate"}, {6.0, 55.0, 30.0, 520.0}, 30.0},
            {"achocolatado", {"achocolatado", "nescau", "toddy"}, {5.0, 85.0, 3.0, 390.0}, 20.0},
            {"whey protein", {"whey", "whey protein"}, {75.0, 8.0, 5.0, 390.0}, 30.0},
            {"barra de proteina", {"barra de proteina", "barra proteica"}, {25.0, 35.0, 12.0, 340.0}, 60.0}
        };
        return rules;
    }

    static const FoodRule* best_food_rule_for_item(const string& item) {
        const FoodRule* best = nullptr;
        size_t best_len = 0;
        const auto& rules = food_rules();
        for (const auto& rule : rules) {
            for (const char* alias : rule.aliases) {
                string a = normalize_food_text(alias);
                if (!a.empty() && item.find(a) != string::npos && a.size() > best_len) {
                    best = &rule;
                    best_len = a.size();
                }
            }
        }
        return best;
    }

    static void add_food_rule(Macros& total, const string& item, const FoodRule& rule) {
        double grams = extract_grams(item, default_grams_for_item(item, rule.name, rule.default_grams));
        add_by_grams(total, rule.per_100g, grams);
    }

    static Macros local_estimate(const string& meal_description) {
        // Estimativa local por quantidade. Valores aproximados por 100 g de alimento pronto/cozido.
        // Não substitui tabela nutricional oficial, mas deixa o cálculo coerente com entradas como "200g de arroz".
        std::vector<string> items = split_meal_items(meal_description);
        if (items.empty()) items.push_back(normalize_food_text(meal_description));

        Macros total{0, 0, 0, 0};
        bool matched_any = false;

        for (const string& item : items) {
            bool matched_item = false;
            if (const FoodRule* rule = best_food_rule_for_item(item)) {
                add_food_rule(total, item, *rule);
                matched_item = true;
                matched_any = true;
            }

            // Caso o usuário escreva algo muito genérico, ainda tentamos uma classificação ampla.
            if (!matched_item && item.find("legume") != string::npos) {
                add_by_grams(total, Macros{1.2, 6.0, 0.2, 30.0}, extract_grams(item, 100.0));
                matched_any = true;
            }
            if (!matched_item && item.find("verdura") != string::npos) {
                add_by_grams(total, Macros{1.5, 4.0, 0.2, 25.0}, extract_grams(item, 80.0));
                matched_any = true;
            }
            if (!matched_item && item.find("vegetal") != string::npos) {
                add_by_grams(total, Macros{1.2, 6.0, 0.2, 30.0}, extract_grams(item, 100.0));
                matched_any = true;
            }
        }

        if (!matched_any) {
            // Fallback genérico quando o texto não contém alimentos conhecidos.
            return Macros{6, 18, 5, 140};
        }

        total.proteinas = std::round(total.proteinas);
        total.carboidratos = std::round(total.carboidratos);
        total.gorduras = std::round(total.gorduras);
        total.calorias = std::round(total.calorias);
        return total;
    }

    static SugestaoRefeicao local_suggestion(const string& user_request) {
        string t = util::lower(user_request);
        SugestaoRefeicao s;

        if (has_any(t, {"cafe", "café", "manha", "manhã"})) {
            s.nome = "Café com ovos e fruta";
            s.ingredientes = {"Ovos", "Pão integral", "Banana"};
            s.quantidades = {"2 unidades", "1 fatia", "1 unidade"};
            s.macros = Macros{18, 42, 12, 345};
        } else if (has_any(t, {"janta", "noite", "leve"})) {
            s.nome = "Omelete com salada";
            s.ingredientes = {"Ovos", "Tomate", "Alface", "Queijo"};
            s.quantidades = {"2 unidades", "1 unidade", "à vontade", "1 fatia pequena"};
            s.macros = Macros{22, 10, 17, 290};
        } else if (has_any(t, {"massa", "ganhar", "proteina", "proteína"})) {
            s.nome = "Prato com frango e arroz";
            s.ingredientes = {"Frango grelhado", "Arroz", "Feijão", "Salada"};
            s.quantidades = {"150 g", "4 colheres", "1 concha", "à vontade"};
            s.macros = Macros{42, 62, 12, 530};
        } else {
            s.nome = "Prato simples do dia";
            s.ingredientes = {"Arroz", "Feijão", "Frango", "Salada"};
            s.quantidades = {"3 colheres", "1 concha", "120 g", "à vontade"};
            s.macros = Macros{34, 55, 10, 455};
        }

        return s;
    }


    static size_t curl_write(char* ptr, size_t size, size_t nmemb, void* userdata) {
        auto* s = static_cast<string*>(userdata);
        s->append(ptr, size * nmemb);
        return size * nmemb;
    }

    string call_gemini(const string& prompt, const string& response_schema_json) {
        CURL* curl = curl_easy_init();
        if (!curl) throw std::runtime_error("curl_easy_init falhou");
        char* key_esc = curl_easy_escape(curl, api_key_.c_str(), 0);
        string url = "https://generativelanguage.googleapis.com/v1beta/models/" + model_ + ":generateContent?key=" + (key_esc ? key_esc : "");
        if (key_esc) curl_free(key_esc);
        string body = "{\"contents\":[{\"parts\":[{\"text\":\"" + util::json_escape(prompt) + "\"}]}],"
                      "\"generationConfig\":{\"responseMimeType\":\"application/json\",\"temperature\":0.0,\"responseSchema\":" + response_schema_json + "}}";
        string response;
        struct curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
        CURLcode rc = curl_easy_perform(curl);
        long http_code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        if (rc != CURLE_OK) throw std::runtime_error(string("Erro na chamada Gemini: ") + curl_easy_strerror(rc));
        if (http_code < 200 || http_code >= 300) throw std::runtime_error("Gemini HTTP " + std::to_string(http_code) + ": " + response.substr(0, 500));
        auto text = mini_json::find_string_value(response, "text");
        if (!text) throw std::runtime_error("Resposta do Gemini não contém candidates[0].content.parts[0].text");
        return *text;
    }

    string api_key_;
    string model_;
};

struct Session {
    string id;
    int user_id = 0;
    string csrf;
    std::chrono::system_clock::time_point created;
};

class SessionManager {
public:
    Session& ensure(const std::optional<string>& sid) {
        std::lock_guard<std::mutex> lock(mu_);
        if (sid) {
            auto it = sessions_.find(*sid);
            if (it != sessions_.end()) return it->second;
        }
        Session s;
        s.id = util::random_hex(32);
        s.csrf = util::random_hex(32);
        s.created = std::chrono::system_clock::now();
        auto [it, _] = sessions_.emplace(s.id, std::move(s));
        return it->second;
    }

    std::optional<Session> get_copy(const std::optional<string>& sid) {
        if (!sid) return std::nullopt;
        std::lock_guard<std::mutex> lock(mu_);
        auto it = sessions_.find(*sid);
        if (it == sessions_.end()) return std::nullopt;
        return it->second;
    }

    void login(const string& sid, int uid) {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = sessions_.find(sid);
        if (it != sessions_.end()) it->second.user_id = uid;
    }

    void logout(const string& sid) {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = sessions_.find(sid);
        if (it != sessions_.end()) { it->second.user_id = 0; it->second.csrf = util::random_hex(32); }
    }

private:
    std::mutex mu_;
    std::unordered_map<string, Session> sessions_;
};

struct Request {
    string method;
    string path;
    string query_string;
    std::map<string, string> query;
    std::map<string, string> headers;
    std::map<string, string> cookies;
    string body;
};

struct Response {
    int status = 200;
    string content_type = "text/html; charset=utf-8";
    string body;
    std::map<string, string> headers;
};

class PageRenderer {
public:
    explicit PageRenderer(string template_dir = "templates") : template_dir_(std::move(template_dir)) {
        estilos_ = util::read_file(template_dir_ + "/estilos.html");
        if (estilos_.empty()) estilos_ = "<style>body{font-family:sans-serif;background:#f4f6f2;color:#1f2a24}</style>";
    }

    string csrf_input(const string& token) const {
        return "<input type=\"hidden\" name=\"csrf_token\" value=\"" + util::html_escape(token) + "\">";
    }

    string render_page(const string& conteudo, const std::optional<Usuario>& user, const string& csrf, bool mostrar_brand = true) const {
        string brand;
        if (mostrar_brand) {
            brand = R"HTML(
        <header class="brand">
            <div class="brand-icon"><img src="/static/logo.png" alt="Logo EasyTracker" class="brand-logo"></div>
            <div>
                <h1>EasyTracker <span>registro de refeições</span></h1>
            </div>
        </header>
        )HTML";
        }
        string user_bar;
        if (user) {
            user_bar = R"HTML(
        <div class="user-bar">
            <span>)HTML" + util::html_escape(user->nome) + R"HTML(</span>
            <form action="/logout" method="POST" style="margin:0">
                )HTML" + csrf_input(csrf) + R"HTML(
                <button type="submit" class="btn-logout">Sair</button>
            </form>
        </div>)HTML";
        }
        return R"HTML(<!DOCTYPE html>
<html lang="pt-BR">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>EasyTracker</title>
    <meta name="theme-color" content="#0d84d4">
    <link rel="manifest" href="/static/manifest.json">
    <link rel="apple-touch-icon" href="/static/icon-192.png">
    )HTML" + estilos_ + R"HTML(
</head>
<body>
    <div class="app">
        )HTML" + brand + R"HTML(
        )HTML" + user_bar + R"HTML(
        <main class="card">)HTML" + conteudo + R"HTML(</main>
    </div>
</body>
</html>)HTML";
    }

    string macro_cards(const Macros& m) const {
        return R"HTML(
        <div class="macros">
            <div class="macro macro--protein"><div class="name">Proteínas</div><div class="amount">)HTML" + util::fmt_num(m.proteinas) + R"HTML( <small>g</small></div></div>
            <div class="macro macro--carbs"><div class="name">Carboidratos</div><div class="amount">)HTML" + util::fmt_num(m.carboidratos) + R"HTML( <small>g</small></div></div>
            <div class="macro macro--fat"><div class="name">Gorduras</div><div class="amount">)HTML" + util::fmt_num(m.gorduras) + R"HTML( <small>g</small></div></div>
            <div class="macro macro--calories"><div class="name">Calorias</div><div class="amount">)HTML" + util::fmt_num(m.calorias) + R"HTML( <small>kcal</small></div></div>
        </div>
        )HTML";
    }

    string summary_box(const Macros& m, const string& titulo = "Total consumido") const {
        return R"HTML(
        <section class="summary-box">
            <div class="summary-head">
                <div>
                    <p class="summary-kicker">)HTML" + util::html_escape(titulo) + R"HTML(</p>
                    <h3>)HTML" + util::fmt_num(m.calorias) + R"HTML( <span>kcal</span></h3>
                </div>
                <div class="summary-badge">Resumo</div>
            </div>
            <div class="summary-grid">
                <div>
                    <span>Proteínas</span>
                    <strong>)HTML" + util::fmt_num(m.proteinas) + R"HTML(g</strong>
                </div>
                <div>
                    <span>Carboidratos</span>
                    <strong>)HTML" + util::fmt_num(m.carboidratos) + R"HTML(g</strong>
                </div>
                <div>
                    <span>Gorduras</span>
                    <strong>)HTML" + util::fmt_num(m.gorduras) + R"HTML(g</strong>
                </div>
            </div>
        </section>
        )HTML";
    }

    string period_total_panel(const Macros& m) const {
        return R"HTML(
        <section class="period-total-panel">
            <div class="period-calories">
                <span>Total consumido no período</span>
                <strong>)HTML" + util::fmt_num(m.calorias) + R"HTML(</strong>
                <small>kcal</small>
            </div>
            <div class="period-macro-grid">
                <div><span>Proteínas</span><strong>)HTML" + util::fmt_num(m.proteinas) + R"HTML( g</strong></div>
                <div><span>Carboidratos</span><strong>)HTML" + util::fmt_num(m.carboidratos) + R"HTML( g</strong></div>
                <div><span>Gorduras</span><strong>)HTML" + util::fmt_num(m.gorduras) + R"HTML( g</strong></div>
            </div>
        </section>
        )HTML";
    }


    string summary_tabs(const string& ativo) const {
        auto cls = [&](const string& tipo) {
            return string("summary-tab") + (tipo == ativo ? " summary-tab-active" : "");
        };

        return R"HTML(
        <div class="summary-tabs">
            <a href="/resumo?tipo=dia" class=")HTML" + cls("dia") + R"HTML(">Diário</a>
            <a href="/resumo?tipo=semana" class=")HTML" + cls("semana") + R"HTML(">Semanal</a>
            <a href="/resumo?tipo=mes" class=")HTML" + cls("mes") + R"HTML(">Mensal</a>
        </div>
        )HTML";
    }

    string period_stats_panel(const PeriodStats& stats) const {
        string maior = stats.maior_data.empty()
            ? "—"
            : util::html_escape(stats.maior_data) + " · " + util::fmt_num(stats.maior_calorias) + " kcal";
        string menor = stats.menor_data.empty()
            ? "—"
            : util::html_escape(stats.menor_data) + " · " + util::fmt_num(stats.menor_calorias) + " kcal";

        return R"HTML(
        <section class="period-stats">
            <div><span>Refeições</span><strong>)HTML" + std::to_string(stats.refeicoes) + R"HTML(</strong></div>
            <div><span>Média por dia</span><strong>)HTML" + util::fmt_num(stats.media_calorias_dia) + R"HTML( kcal</strong></div>
            <div><span>Maior consumo</span><strong>)HTML" + maior + R"HTML(</strong></div>
            <div><span>Menor consumo</span><strong>)HTML" + menor + R"HTML(</strong></div>
        </section>
        )HTML";
    }

    static MetasDiarias suggested_goals(const Usuario& user, const MetasDiarias& atual) {
        MetasDiarias s = atual;

        double peso = user.peso.value_or(70.0);
        double calorias_base = user.tmb.value_or(2200.0);
        double alvo_calorias = calorias_base * 1.35;

        string objetivo = util::lower(user.objetivo);
        if (objetivo.find("perder") != string::npos || objetivo.find("emagrecer") != string::npos) {
            alvo_calorias -= 300.0;
        } else if (objetivo.find("ganhar") != string::npos || objetivo.find("massa") != string::npos) {
            alvo_calorias += 300.0;
        }

        if (alvo_calorias < 1500.0) alvo_calorias = 1500.0;
        if (alvo_calorias > 4500.0) alvo_calorias = 4500.0;

        s.calorias = std::round(alvo_calorias);
        s.proteinas = std::round(peso * 1.8);
        s.gorduras = std::round(peso * 0.8);
        s.carboidratos = std::round(std::max(80.0, (s.calorias - s.proteinas * 4.0 - s.gorduras * 9.0) / 4.0));
        return s;
    }

    string progress_bars(const Macros& total, const MetasDiarias& meta) const {
        return R"HTML(<div class="progress-panel">
            <h3>Progresso das metas do dia</h3>)HTML" +
            progress_item("Calorias", total.calorias, meta.calorias, "kcal", "calories") +
            progress_item("Proteínas", total.proteinas, meta.proteinas, "g", "protein") +
            progress_item("Carboidratos", total.carboidratos, meta.carboidratos, "g", "carbs") +
            progress_item("Gorduras", total.gorduras, meta.gorduras, "g", "fat") +
        R"HTML(</div>)HTML";
    }

    string meal_history_list(const std::vector<Refeicao>& refeicoes, const string& csrf, const string& redirect_url = "/contato") const {
        if (refeicoes.empty()) return "<p class=\"empty-history\">Nenhuma refeição registrada nesse dia.</p>";
        string itens;
        for (auto it = refeicoes.rbegin(); it != refeicoes.rend(); ++it) {
            const auto& r = *it;
            itens += R"HTML(
            <li class="meal-entry">
                <div class="meal-entry-header">
                    <strong>)HTML" + util::html_escape(r.texto) + R"HTML(</strong>
                    <span class="meal-entry-time">)HTML" + util::html_escape(r.horario) + R"HTML(</span>
                </div>
                <p class="meal-entry-macros">
                    <span>)HTML" + util::fmt_num(r.calorias) + R"HTML( kcal</span>
                    · P )HTML" + util::fmt_num(r.proteinas) + R"HTML(g · C )HTML" + util::fmt_num(r.carboidratos) + R"HTML(g · G )HTML" + util::fmt_num(r.gorduras) + R"HTML(g
                </p>
                <div class="entry-actions">
                    <a class="btn-small" href="/refeicao/editar?id=)HTML" + std::to_string(r.id) + R"HTML(&redirect=)HTML" + util::url_encode(redirect_url) + R"HTML(">Editar</a>
                    <form action="/contato/remover" method="POST" onsubmit="return confirm('Remover esta refeição?');">
                        )HTML" + csrf_input(csrf) + R"HTML(
                        <input type="hidden" name="id" value=")HTML" + std::to_string(r.id) + R"HTML(">
                        <input type="hidden" name="redirect" value=")HTML" + util::html_escape(redirect_url) + R"HTML(">
                        <button type="submit" class="btn-remove">Remover</button>
                    </form>
                </div>
            </li>
            )HTML";
        }
        return "<ul class=\"meal-history\">" + itens + "</ul>";
    }

    string render_home(const Macros& totais, const MetasDiarias& metas, const Usuario& user, const string& csrf, bool metas_padrao_aplicadas = false) const {
        string aviso_metas = metas_padrao_aplicadas
            ? R"HTML(<div class="app-notice"><strong>Metas configuradas automaticamente.</strong><br>Inserimos uma sugestão padrão de metas com base no seu objetivo e nos dados informados no cadastro. Você pode ajustar tudo na aba <strong>Metas</strong>.</div>)HTML"
            : "";

        string c = R"HTML(
        <h2>Resumo de hoje</h2>
        <p class="subtitle">Anote suas refeições e acompanhe os totais e metas do dia.</p>
        )HTML" + aviso_metas + R"HTML(
        <div class="hero-cal">
            <div class="label">Calorias registradas</div>
            <div class="value">)HTML" + util::fmt_num(totais.calorias) + R"HTML(</div>
            <div class="unit">kcal</div>
        </div>
        )HTML" + progress_bars(totais, metas) + R"HTML(
        <div class="actions">
            <a href="/sobre" class="btn btn-primary">Adicionar refeição</a>
            <a href="/resumo?tipo=dia" class="btn btn-secondary">Resumos</a>
            <a href="/perfil" class="btn btn-secondary">Metas</a>
            <a href="/exportar" class="btn btn-tertiary">Exportar CSV</a>
        </div>
        )HTML";
        return render_page(c, user, csrf);
    }


    string period_history_list(const std::vector<RefeicaoExport>& refeicoes, const string& csrf, const string& redirect_url) const {
        if (refeicoes.empty()) return "<p class=\"empty-history\">Nenhuma refeição encontrada nesse recorte.</p>";
        string itens;
        for (auto it = refeicoes.rbegin(); it != refeicoes.rend(); ++it) {
            const auto& row = *it;
            const auto& r = row.refeicao;
            string redirect_encoded = util::url_encode(redirect_url);
            itens += R"HTML(
            <li class="meal-entry">
                <div class="meal-entry-header">
                    <strong>)HTML" + util::html_escape(r.texto) + R"HTML(</strong>
                    <span class="meal-entry-time">)HTML" + util::html_escape(row.data + " · " + r.horario) + R"HTML(</span>
                </div>
                <p class="meal-entry-macros">
                    <span>)HTML" + util::fmt_num(r.calorias) + R"HTML( kcal</span>
                    · P )HTML" + util::fmt_num(r.proteinas) + R"HTML(g · C )HTML" + util::fmt_num(r.carboidratos) + R"HTML(g · G )HTML" + util::fmt_num(r.gorduras) + R"HTML(g
                </p>
                <div class="entry-actions">
                    <a class="btn-small" href="/refeicao/editar?id=)HTML" + std::to_string(r.id) + R"HTML(&redirect=)HTML" + redirect_encoded + R"HTML(">Editar</a>
                    <form action="/contato/remover" method="POST" onsubmit="return confirm('Remover esta refeição?');">
                        )HTML" + csrf_input(csrf) + R"HTML(
                        <input type="hidden" name="id" value=")HTML" + std::to_string(r.id) + R"HTML(">
                        <input type="hidden" name="redirect" value=")HTML" + util::html_escape(redirect_url) + R"HTML(">
                        <button type="submit" class="btn-remove">Remover</button>
                    </form>
                </div>
            </li>
            )HTML";
        }
        return "<ul class=\"meal-history\">" + itens + "</ul>";
    }

    string render_period_summary(const string& tipo, const string& titulo, const string& inicio, const string& fim,
                                 const Macros& totais, const MetasDiarias& metas,
                                 const PeriodStats& stats,
                                 const std::vector<RefeicaoExport>& refeicoes,
                                 const Usuario& user, const string& csrf) const {
        (void)metas;
        string periodo = inicio == fim ? inicio : inicio + " até " + fim;
        string redirect_url = "/resumo?tipo=" + util::url_encode(tipo);
        if (tipo == "personalizado") {
            redirect_url += "&inicio=" + util::url_encode(inicio) + "&fim=" + util::url_encode(fim);
        }
        string c = R"HTML(
        <h2>)HTML" + util::html_escape(titulo) + R"HTML(</h2>
        <p class="subtitle">Período: )HTML" + util::html_escape(periodo) + R"HTML(</p>
        )HTML" + summary_tabs(tipo) + period_total_panel(totais) + period_stats_panel(stats) + R"HTML(
        <form id="recorte-personalizado" class="filter-form" method="GET" action="/resumo">
            <input type="hidden" name="tipo" value="personalizado">
            <p class="subtitle" style="margin-bottom:0.6rem;">Recorte personalizado</p>
            <div class="form-grid">
                <div><label>Data inicial</label><input name="inicio" type="date" value=")HTML" + util::html_escape(inicio) + R"HTML("></div>
                <div><label>Data final</label><input name="fim" type="date" value=")HTML" + util::html_escape(fim) + R"HTML("></div>
            </div>
            <button class="btn btn-secondary" type="submit">Ver personalizado</button>
        </form>
        <div class="btn-row">
            <a class="btn btn-primary" href="/exportar?download=1&tipo=)HTML" + util::html_escape(tipo) + R"HTML(&inicio=)HTML" + util::html_escape(inicio) + R"HTML(&fim=)HTML" + util::html_escape(fim) + R"HTML(">Exportar CSV do resumo atual</a>
            <a class="btn btn-secondary" href="/">Voltar ao início</a>
        </div>
        <p class="subtitle" style="margin-top: 1.5rem; margin-bottom: 0.5rem;">Refeições encontradas no período</p>
        )HTML" + period_history_list(refeicoes, csrf, redirect_url) + R"HTML(
        )HTML";
        return render_page(c, user, csrf);
    }

    string render_add_meal_form(const Usuario& user, const string& csrf, const string& erro = "") const {
        string err = erro.empty() ? "" : "<p class=\"form-error\">" + util::html_escape(erro) + "</p>";
        string c = R"HTML(
        <h2>Registrar refeição</h2>
        <p class="subtitle">Anote sua refeição como você falaria no dia a dia. O cálculo é feito automaticamente com base nos alimentos reconhecidos.</p>
        )HTML" + err + R"HTML(
        <section class="suggestion-box">
            <div class="suggestion-header">
                <div>
                    <h3>Pedir sugestão com Gemini</h3>
                    <p>Digite o tipo de refeição que você quer. O Gemini monta uma sugestão com quantidades para preencher abaixo.</p>
                </div>
            </div>
            <div class="suggestion-controls">
                <input id="pedido-sugestao" type="text" placeholder="Ex.: almoço leve, café da manhã, janta com proteína">
                <select id="objetivo-sugestao">
                    <option value="equilibrada">Equilibrada</option>
                    <option value="rica em proteína">Rica em proteína</option>
                    <option value="leve">Leve</option>
                    <option value="baixa em carboidrato">Baixa em carboidrato</option>
                    <option value="vegetariana">Vegetariana</option>
                    <option value="pré-treino">Pré-treino</option>
                    <option value="pós-treino">Pós-treino</option>
                </select>
                <button type="button" class="btn btn-secondary" onclick="gerarSugestaoGemini()">Sugerir refeição</button>
            </div>
            <div id="sugestao-refeicao" class="suggestion-result" style="display:none;">
                <div>
                    <strong id="sugestao-titulo">Sugestão</strong>
                    <p id="sugestao-texto"></p>
                </div>
                <button type="button" class="btn-small" onclick="usarSugestao()">Usar sugestão</button>
            </div>
        </section>

        <form action="/sobre" method="POST">
            )HTML" + csrf_input(csrf) + R"HTML(
            <div>
                <label for="ref">Descrição da refeição</label>
                <textarea id="ref" name="ref" placeholder="Ex.: 150g de arroz, 150g de feijão e um bife médio" required></textarea>
            </div>
            <button type="submit" class="btn btn-primary">Registrar refeição</button>
        </form>
        <div class="btn-row"><a href="/" class="btn btn-secondary">← Voltar ao início</a></div>

        <script>
            let ultimaSugestao = "";

            async function gerarSugestaoGemini() {
                const pedido = document.getElementById("pedido-sugestao").value.trim();
                const objetivo = document.getElementById("objetivo-sugestao").value;
                const box = document.getElementById("sugestao-refeicao");
                const titulo = document.getElementById("sugestao-titulo");
                const texto = document.getElementById("sugestao-texto");

                if (!pedido) {
                    ultimaSugestao = "";
                    titulo.textContent = "Digite um pedido";
                    texto.textContent = "Exemplo: almoço leve, café da manhã ou janta com proteína.";
                    box.style.display = "flex";
                    return;
                }

                ultimaSugestao = "";
                titulo.textContent = "Gerando sugestão com Gemini...";
                texto.textContent = "Aguarde um instante. A sugestão será criada com quantidades simples.";
                box.style.display = "flex";

                try {
                    const body = new URLSearchParams();
                    body.append("csrf_token", ")HTML" + util::html_escape(csrf) + R"HTML(");
                    body.append("pedido", pedido);
                    body.append("objetivo", objetivo);

                    const resposta = await fetch("/sugestao/refeicao", {
                        method: "POST",
                        headers: {"Content-Type": "application/x-www-form-urlencoded"},
                        body: body.toString()
                    });

                    const dados = await resposta.json();
                    if (!resposta.ok || dados.erro) {
                        throw new Error(dados.erro || "Falha ao gerar sugestão.");
                    }

                    ultimaSugestao = dados.texto || "";
                    titulo.textContent = dados.nome || "Sugestão de refeição";
                    texto.textContent = ultimaSugestao || "O Gemini respondeu, mas não retornou uma refeição utilizável.";
                } catch (erro) {
                    ultimaSugestao = "";
                    titulo.textContent = "Não foi possível gerar agora";
                    texto.textContent = erro.message || "Verifique se a chave do Gemini está configurada no arquivo .env.";
                }
            }

            function usarSugestao() {
                if (!ultimaSugestao) return;
                document.getElementById("ref").value = ultimaSugestao;
                document.getElementById("ref").focus();
            }
        </script>
        )HTML";
        return render_page(c, user, csrf);
    }

    string render_meal_registered(const string& texto, const Macros& macros, const std::vector<string>& desconhecidos, const Usuario& user, const string& csrf) const {
        string aviso;
        if (!desconhecidos.empty()) {
            aviso = "<div class=\"unrecognized-warning\"><strong>Atenção:</strong> alguns itens podem não ter sido reconhecidos no cálculo local: ";
            for (size_t i = 0; i < desconhecidos.size(); ++i) {
                if (i) aviso += ", ";
                aviso += util::html_escape(desconhecidos[i]);
            }
            aviso += ". Confira a estimativa antes de usar como referência.</div>";
        }

        string c = R"HTML(
            <div class="text-center">
                <div class="success-icon">✓</div>
                <h2>Refeição registrada</h2>
                <p class="subtitle">Os valores foram adicionados ao resumo de hoje.</p>
            </div>
            <p class="meal-name"><strong>)HTML" + util::html_escape(texto) + R"HTML(</strong></p>
            <p class="subtitle" style="margin-bottom: 0.75rem;">Estimativa da refeição:</p>
            )HTML" + aviso + macro_cards(macros) + R"HTML(
            <div class="btn-row">
                <a href="/sobre" class="btn btn-primary">Adicionar outra refeição</a>
                <a href="/" class="btn btn-secondary">Voltar ao início</a>
            </div>
        )HTML";
        return render_page(c, user, csrf);
    }

    string render_daily_consumption(const Macros& totais, const MetasDiarias& metas, const std::vector<Refeicao>& refeicoes, int meal_count, const Usuario& user, const string& csrf, const string& data) const {
        string subtitulo;
        if (meal_count == 1) subtitulo = "Totais de 1 refeição registrada em " + data + ".";
        else if (meal_count) subtitulo = "Totais de " + std::to_string(meal_count) + " refeições registradas em " + data + ".";
        else subtitulo = "Nenhuma refeição registrada em " + data + ".";
        string c = R"HTML(
        <h2>Consumo por data</h2>
        <form class="filter-form" method="GET" action="/contato">
            <label for="data">Escolher data</label>
            <div class="inline-row">
                <input id="data" name="data" type="date" value=")HTML" + util::html_escape(data) + R"HTML(">
                <button class="btn btn-secondary" type="submit">Ver</button>
            </div>
        </form>
        <p class="subtitle">)HTML" + subtitulo + R"HTML(</p>
        )HTML" + summary_box(totais, "Total da data") + progress_bars(totais, metas) + R"HTML(
        <p class="subtitle" style="margin-top: 1.5rem; margin-bottom: 0.5rem;">Histórico da data</p>
        )HTML" + meal_history_list(refeicoes, csrf, "/contato?data=" + data) + R"HTML(
        <div class="btn-row">
            <a href="/sobre" class="btn btn-primary">Adicionar refeição</a>
            <a href="/" class="btn btn-secondary">Voltar ao início</a>
        </div>
        )HTML";
        return render_page(c, user, csrf);
    }

    string render_edit_meal(const Refeicao& r, const Usuario& user, const string& csrf, const string& erro = "", const string& redirect_url = "/resumo?tipo=dia") const {
        string err = erro.empty() ? "" : "<p class=\"form-error\">" + util::html_escape(erro) + "</p>";
        string c = R"HTML(
        <h2>Editar refeição</h2>
        <p class="subtitle">Ajuste o texto ou corrija os valores nutricionais manualmente.</p>
        )HTML" + err + R"HTML(
        <form action="/refeicao/editar" method="POST">
            )HTML" + csrf_input(csrf) + R"HTML(
            <input type="hidden" name="id" value=")HTML" + std::to_string(r.id) + R"HTML(">
            <input type="hidden" name="redirect" value=")HTML" + util::html_escape(redirect_url) + R"HTML(">
            <div>
                <label for="ref">Descrição</label>
                <textarea id="ref" name="ref" required>)HTML" + util::html_escape(r.texto) + R"HTML(</textarea>
            </div>
            <div class="form-grid">
                <div><label>Proteínas (g)</label><input name="proteinas" type="number" min="0" max="500" step="0.1" value=")HTML" + util::fmt_num(r.proteinas) + R"HTML("></div>
                <div><label>Carboidratos (g)</label><input name="carboidratos" type="number" min="0" max="1000" step="0.1" value=")HTML" + util::fmt_num(r.carboidratos) + R"HTML("></div>
                <div><label>Gorduras (g)</label><input name="gorduras" type="number" min="0" max="500" step="0.1" value=")HTML" + util::fmt_num(r.gorduras) + R"HTML("></div>
                <div><label>Calorias (kcal)</label><input name="calorias" type="number" min="0" max="10000" step="1" value=")HTML" + util::fmt_num(r.calorias) + R"HTML("></div>
            </div>
            <button type="submit" class="btn btn-primary">Salvar alterações</button>
        </form>
        <div class="btn-row"><a href=")HTML" + util::html_escape(redirect_url) + R"HTML(" class="btn btn-secondary">Voltar</a></div>
        )HTML";
        return render_page(c, user, csrf);
    }

    string render_profile(const Usuario& user, const MetasDiarias& metas, const string& csrf, const string& erro = "", const string& ok = "") const {
        string msg;
        if (!erro.empty()) msg = "<p class=\"form-error\">" + util::html_escape(erro) + "</p>";
        if (!ok.empty()) msg += "<p class=\"form-ok\">" + util::html_escape(ok) + "</p>";
        string tmb = user.tmb ? util::fmt_num(*user.tmb) + " kcal/dia" : "não calculada";
        MetasDiarias sugeridas = suggested_goals(user, metas);

        string c = R"HTML(
        <h2>Perfil e metas</h2>
        <p class="subtitle">Ajuste suas metas diárias. Elas alimentam as barras de progresso do resumo.</p>
        <div class="profile-summary">
            <p><strong>)HTML" + util::html_escape(user.nome) + R"HTML(</strong> · )HTML" + util::html_escape(user.email) + R"HTML(</p>
            <p>TMB estimada: <strong>)HTML" + util::html_escape(tmb) + R"HTML(</strong></p>
        </div>
        )HTML" + msg + R"HTML(
        <section class="goal-suggestion">
            <div>
                <h3>Sugestão automática de metas</h3>
                <p>Baseada no peso, TMB e objetivo informados no cadastro.</p>
            </div>
            <div class="goal-suggestion-values">
                <span>)HTML" + util::fmt_num(sugeridas.calorias) + R"HTML( kcal</span>
                <span>P )HTML" + util::fmt_num(sugeridas.proteinas) + R"HTML(g</span>
                <span>C )HTML" + util::fmt_num(sugeridas.carboidratos) + R"HTML(g</span>
                <span>G )HTML" + util::fmt_num(sugeridas.gorduras) + R"HTML(g</span>
            </div>
            <button type="button" class="btn btn-secondary" onclick="usarMetasSugeridas()">Usar sugestão</button>
        </section>

        <form action="/perfil" method="POST">
            )HTML" + csrf_input(csrf) + R"HTML(
            <div class="form-grid">
                <div><label>Meta de proteínas (g)</label><input id="meta-proteinas" name="proteinas" type="number" min="0" max="500" step="1" value=")HTML" + util::fmt_num(metas.proteinas) + R"HTML("></div>
                <div><label>Meta de carboidratos (g)</label><input id="meta-carboidratos" name="carboidratos" type="number" min="0" max="1000" step="1" value=")HTML" + util::fmt_num(metas.carboidratos) + R"HTML("></div>
                <div><label>Meta de gorduras (g)</label><input id="meta-gorduras" name="gorduras" type="number" min="0" max="500" step="1" value=")HTML" + util::fmt_num(metas.gorduras) + R"HTML("></div>
                <div><label>Meta de calorias (kcal)</label><input id="meta-calorias" name="calorias" type="number" min="800" max="8000" step="1" value=")HTML" + util::fmt_num(metas.calorias) + R"HTML("></div>
            </div>
            <button type="submit" class="btn btn-primary">Salvar metas</button>
        </form>
        <div class="btn-row"><a href="/" class="btn btn-secondary">Voltar ao início</a></div>
        <script>
            function usarMetasSugeridas() {
                document.getElementById("meta-proteinas").value = ")HTML" + util::fmt_num(sugeridas.proteinas) + R"HTML(";
                document.getElementById("meta-carboidratos").value = ")HTML" + util::fmt_num(sugeridas.carboidratos) + R"HTML(";
                document.getElementById("meta-gorduras").value = ")HTML" + util::fmt_num(sugeridas.gorduras) + R"HTML(";
                document.getElementById("meta-calorias").value = ")HTML" + util::fmt_num(sugeridas.calorias) + R"HTML(";
            }
        </script>
        )HTML";
        return render_page(c, user, csrf);
    }

    string render_export_form(const Usuario& user, const string& csrf, const string& inicio, const string& fim) const {
        string hoje = util::now_date();
        string c = R"HTML(
        <h2>Exportar CSV</h2>
        <p class="subtitle">Escolha o mesmo tipo de recorte dos resumos e baixe os registros em CSV.</p>
        <form method="GET" action="/exportar">
            <input type="hidden" name="download" value="1">
            <div>
                <label for="tipo">Recorte</label>
                <select id="tipo" name="tipo">
                    <option value="dia">Dia escolhido</option>
                    <option value="semana">Semana da data escolhida</option>
                    <option value="mes">Mês da data escolhida</option>
                    <option value="personalizado">Personalizado</option>
                </select>
            </div>
            <div class="form-grid">
                <div><label>Data base / inicial</label><input name="inicio" type="date" value=")HTML" + util::html_escape(inicio.empty() ? hoje : inicio) + R"HTML("></div>
                <div><label>Data final, se personalizado</label><input name="fim" type="date" value=")HTML" + util::html_escape(fim.empty() ? hoje : fim) + R"HTML("></div>
            </div>
            <button class="btn btn-primary" type="submit">Baixar CSV</button>
        </form>
        <div class="btn-row">
            <a href="/resumo?tipo=semana" class="btn btn-secondary">Ver resumo semanal</a>
            <a href="/resumo?tipo=mes" class="btn btn-secondary">Ver resumo mensal</a>
            <a href="/" class="btn btn-secondary">Voltar ao início</a>
        </div>
        )HTML";
        return render_page(c, user, csrf);
    }

    string render_login_form(const string& csrf, const string& erro = "") const {
        string err = erro.empty() ? "" : "<p class=\"form-error\">" + util::html_escape(erro) + "</p>";
        string c = R"HTML(
        <h2>Entrar</h2>
        <p class="subtitle">Acesse sua conta para registrar refeições.</p>
        )HTML" + err + R"HTML(
        <form action="/login" method="POST">
            )HTML" + csrf_input(csrf) + R"HTML(
            <div><label for="email">Email</label><input id="email" name="email" type="email" required autocomplete="email"></div>
            <div><label for="senha">Senha</label><input id="senha" name="senha" type="password" required autocomplete="current-password"></div>
            <button type="submit" class="btn btn-primary">Entrar</button>
        </form>
        <div class="btn-row"><a href="/cadastro" class="btn btn-secondary">Criar conta</a></div>
        )HTML";
        return render_page(c, std::nullopt, csrf, true);
    }

    string render_register_form(const string& csrf, const string& erro = "", string nome = "", string email = "", string sexo = "", string peso = "", string altura = "", string idade = "", string objetivo = "") const {
        string html = util::read_file(template_dir_ + "/register.html");
        if (html.empty()) return render_page("<h2>Criar conta</h2><p>Template register.html ausente.</p>", std::nullopt, csrf, false);
        util::replace_all(html, "[[CSRF]]", csrf_input(csrf));
        util::replace_all(html, "[[ERRO]]", erro.empty() ? "" : "<p class=\"form-error\">" + util::html_escape(erro) + "</p>");
        util::replace_all(html, "[[NOME]]", util::html_escape(nome));
        util::replace_all(html, "[[EMAIL]]", util::html_escape(email));
        util::replace_all(html, "[[PESO]]", util::html_escape(peso));
        util::replace_all(html, "[[ALTURA]]", util::html_escape(altura));
        util::replace_all(html, "[[IDADE]]", util::html_escape(idade));
        util::replace_all(html, "[[SEXO]]", util::html_escape(sexo));
        util::replace_all(html, "[[OBJETIVO]]", util::html_escape(objetivo));
        return render_page(html, std::nullopt, csrf, false);
    }

    string render_error(const string& titulo, const string& msg, const std::optional<Usuario>& user, const string& csrf) const {
        string c = "<h2>" + util::html_escape(titulo) + "</h2><p class='subtitle'>" + util::html_escape(msg) + "</p><div class='btn-row'><a class='btn btn-secondary' href='/'>Voltar</a></div>";
        return render_page(c, user, csrf);
    }

private:
    string progress_item(const string& label, double value, double goal, const string& unit, const string& kind) const {
        double pct = goal > 0 ? (value / goal) * 100.0 : 0.0;
        if (pct < 0) pct = 0;
        double bar = pct > 100.0 ? 100.0 : pct;
        std::ostringstream ss;
        ss << "<div class='progress-item progress-" << kind << "'>"
           << "<div class='progress-top'><span>" << util::html_escape(label) << "</span><strong>"
           << util::fmt_num(value) << " / " << util::fmt_num(goal) << " " << util::html_escape(unit) << "</strong></div>"
           << "<div class='progress-track'><div class='progress-fill' style='width:" << std::fixed << std::setprecision(1) << bar << "%'></div></div>"
           << "<small>" << util::fmt_num(pct) << "% da meta</small></div>";
        return ss.str();
    }

    string template_dir_;
    string estilos_;
};

class EasyTrackerApp {
public:
    EasyTrackerApp(Database& db, SessionManager& sessions, NutricaoAIService& ai, PageRenderer& pages, string static_dir = "static")
        : db_(db), sessions_(sessions), ai_(ai), pages_(pages), user_store_(db), static_dir_(std::move(static_dir)) {}

    Response handle(const Request& req) {
        try {
            if (util::starts_with(req.path, "/static/")) return serve_static(req.path);

            auto sid = cookie_value(req, "ETSESSION");
            auto sess_copy = sessions_.get_copy(sid);
            std::optional<Usuario> user;
            if (sess_copy && sess_copy->user_id > 0) user = user_store_.buscar_por_id(sess_copy->user_id);

            if (req.path == "/login") return route_login(req, sid, user);
            if (req.path == "/cadastro") return route_cadastro(req, sid, user);
            if (req.path == "/logout") return route_logout(req, sid);

            if (!user || !sess_copy) return redirect_login(req.path + (req.query_string.empty() ? "" : "?" + req.query_string));
            Session& sess = sessions_.ensure(sid);

            if (req.method == "POST" && !check_csrf(req, sess.csrf)) {
                return error_response(400, "CSRF inválido", "Atualize a página e tente novamente.", user, sess.csrf);
            }

            RefeicaoStore store(db_, user->id);
            MetaStore metas_store(db_, user->id);
            MetasDiarias metas = metas_store.get();

            if (req.path == "/" && req.method == "GET") {
                bool metas_padrao_aplicadas = req.query.count("metas_padrao") && req.query.at("metas_padrao") == "1";
                return html(pages_.render_home(store.totals(), metas, *user, sess.csrf, metas_padrao_aplicadas), sess.id);
            }
            if (req.path == "/sobre" && req.method == "GET") {
                return html(pages_.render_add_meal_form(*user, sess.csrf), sess.id);
            }
            if (req.path == "/sobre" && req.method == "POST") {
                auto form = util::parse_urlencoded(req.body);
                string refe = util::trim(form["ref"]);
                string erro = validate_meal_text(refe);
                if (!erro.empty()) return html(pages_.render_add_meal_form(*user, sess.csrf, erro), sess.id);

                Macros macros = ai_.estimate_macros(refe);
                normalize_macros(macros);

                store.add_from_text(refe, macros);
                std::vector<string> desconhecidos = ai_.enabled() ? std::vector<string>{} : ai_.unrecognized_items(refe);
                return html(pages_.render_meal_registered(refe, macros, desconhecidos, *user, sess.csrf), sess.id);
            }
            if (req.path == "/contato" && req.method == "GET") {
                string data = req.query.count("data") ? req.query.at("data") : util::now_date();
                if (!valid_date(data)) data = util::now_date();
                return html(pages_.render_daily_consumption(store.totals_by_date(data), metas, store.list_by_date(data), store.count_by_date(data), *user, sess.csrf, data), sess.id);
            }
            if (req.path == "/contato/remover" && req.method == "POST") {
                auto form = util::parse_urlencoded(req.body);
                int id = 0;
                try { id = std::stoi(form["id"]); } catch (...) { id = 0; }
                store.remove(id);

                string destino = form.count("redirect") ? form["redirect"] : "/resumo?tipo=dia";
                if (!safe_local_redirect(destino)) {
                    destino = "/resumo?tipo=dia";
                }
                return redirect(destino, sess.id);
            }
            if (req.path == "/refeicao/editar") {
                return route_edit_meal(req, sess, *user, store);
            }
            if (req.path == "/perfil") {
                return route_perfil(req, sess, *user, metas_store, metas);
            }
            if (req.path == "/resumo") {
                return route_resumo(req, sess, *user, store, metas);
            }
            if (req.path == "/exportar") {
                return route_exportar(req, sess, *user, store);
            }
            if (req.path == "/sugestao/refeicao" && req.method == "POST") {
                Response r;
                r.content_type = "application/json; charset=utf-8";
                set_cookie(r, sess.id);

                if (!ai_.enabled()) {
                    r.status = 503;
                    r.body = "{\"erro\":\"Chave do Gemini não configurada. Abra o arquivo .env e preencha GOOGLE_API_KEY.\"}";
                    return r;
                }

                auto form = util::parse_urlencoded(req.body);
                string pedido = util::trim(form["pedido"]);
                string objetivo = util::trim(form["objetivo"]);
                if (pedido.empty()) pedido = "refeição simples";
                if (!objetivo.empty()) pedido += ". Objetivo da sugestão: " + objetivo;

                try {
                    SugestaoRefeicao sugestao = ai_.generate_suggestion(pedido);
                    string texto_refeicao = suggestion_to_meal_text(sugestao);

                    r.status = 200;
                    r.body = "{\"nome\":\"" + util::json_escape(sugestao.nome.empty() ? "Sugestão de refeição" : sugestao.nome) +
                             "\",\"texto\":\"" + util::json_escape(texto_refeicao) + "\"}";
                    return r;
                } catch (const std::exception& e) {
                    r.status = 502;
                    r.body = "{\"erro\":\"Não foi possível consultar o Gemini agora: " + util::json_escape(e.what()) + "\"}";
                    return r;
                }
            }

            return error_response(404, "Página não encontrada", "Rota não implementada.", user, sess.csrf);
        } catch (const std::exception& e) {
            auto sid = cookie_value(req, "ETSESSION");
            Session& sess = sessions_.ensure(sid);
            std::optional<Usuario> user;
            auto sc = sessions_.get_copy(sess.id);
            if (sc && sc->user_id > 0) user = user_store_.buscar_por_id(sc->user_id);
            return error_response(500, "Ops, algo saiu errado", e.what(), user, sess.csrf, sess.id);
        }
    }

private:
    static double stod0(const string& s) { try { return std::stod(s); } catch (...) { return 0.0; } }

    static string suggestion_to_meal_text(const SugestaoRefeicao& s) {
        if (!s.ingredientes.empty()) {
            string out;
            for (size_t i = 0; i < s.ingredientes.size(); ++i) {
                string quantidade = i < s.quantidades.size() ? util::trim(s.quantidades[i]) : "";
                string ingrediente = util::trim(s.ingredientes[i]);
                if (ingrediente.empty()) continue;
                if (!out.empty()) out += ", ";
                if (!quantidade.empty() && quantidade != "—" && quantidade != "-") {
                    out += quantidade + " de " + ingrediente;
                } else {
                    out += ingrediente;
                }
            }
            if (!out.empty()) return out;
        }
        if (!s.nome.empty()) return s.nome;
        return "150g de arroz, 100g de feijão, 120g de frango e salada";
    }


    static bool valid_email(const string& email) {
        size_t at = email.find('@');
        if (at == string::npos || at == 0) return false;
        string domain = email.substr(at + 1);
        return domain.find('.') != string::npos;
    }

    static bool valid_date(const string& s) {
        static const std::regex re(R"(^\d{4}-\d{2}-\d{2}$)");
        if (!std::regex_match(s, re)) return false;
        try {
            int y = std::stoi(s.substr(0, 4));
            int m = std::stoi(s.substr(5, 2));
            int d = std::stoi(s.substr(8, 2));
            if (y < 1900 || y > 2200 || m < 1 || m > 12 || d < 1 || d > 31) return false;
            std::tm tm{};
            tm.tm_year = y - 1900;
            tm.tm_mon = m - 1;
            tm.tm_mday = d;
            tm.tm_isdst = -1;
            std::mktime(&tm);
            return tm.tm_year == y - 1900 && tm.tm_mon == m - 1 && tm.tm_mday == d;
        } catch (...) {
            return false;
        }
    }

    static string validate_meal_text(const string& refe) {
        if (refe.size() < 3) return "A refeição precisa ter pelo menos 3 caracteres. Exemplo: 150g de arroz e 120g de frango.";
        if (refe.size() > 300) return "A descrição ficou muito longa. Use até 300 caracteres e separe a refeição em partes mais simples.";
        return "";
    }

    static bool safe_local_redirect(const string& location) {
        if (location.empty() || location[0] != '/') return false;
        if (util::starts_with(location, "//")) return false;
        for (unsigned char c : location) {
            if (c < 0x20 || c == 0x7F) return false;
        }
        return true;
    }

    static void normalize_macros(Macros& m) {
        if (!std::isfinite(m.proteinas) || m.proteinas < 0) m.proteinas = 0;
        if (!std::isfinite(m.carboidratos) || m.carboidratos < 0) m.carboidratos = 0;
        if (!std::isfinite(m.gorduras) || m.gorduras < 0) m.gorduras = 0;
        if (!std::isfinite(m.calorias) || m.calorias < 0) m.calorias = 0;
        if (m.proteinas > 500) m.proteinas = 500;
        if (m.carboidratos > 1000) m.carboidratos = 1000;
        if (m.gorduras > 500) m.gorduras = 500;
        if (m.calorias > 10000) m.calorias = 10000;
    }

    static std::pair<string, Macros> parse_macros_from_form(const std::map<string,string>& f) {
        Macros m;
        try {
            m.proteinas = stod0(f.count("proteinas") ? f.at("proteinas") : "");
            m.carboidratos = stod0(f.count("carboidratos") ? f.at("carboidratos") : "");
            m.gorduras = stod0(f.count("gorduras") ? f.at("gorduras") : "");
            m.calorias = stod0(f.count("calorias") ? f.at("calorias") : "");
        } catch (...) {
            return {"Valores nutricionais inválidos. Use apenas números nos campos de proteínas, carboidratos, gorduras e calorias.", m};
        }
        normalize_macros(m);
        if (m.proteinas == 0 && m.carboidratos == 0 && m.gorduras == 0 && m.calorias == 0) {
            return {"Preencha ao menos um valor nutricional válido para salvar a edição da refeição.", m};
        }
        return {"", m};
    }

    static std::pair<string, MetasDiarias> parse_metas_from_form(const std::map<string,string>& f) {
        MetasDiarias m;
        m.proteinas = stod0(f.count("proteinas") ? f.at("proteinas") : "");
        m.carboidratos = stod0(f.count("carboidratos") ? f.at("carboidratos") : "");
        m.gorduras = stod0(f.count("gorduras") ? f.at("gorduras") : "");
        m.calorias = stod0(f.count("calorias") ? f.at("calorias") : "");
        if (m.proteinas < 0 || m.proteinas > 500) return {"Meta de proteínas deve ficar entre 0 e 500g.", m};
        if (m.carboidratos < 0 || m.carboidratos > 1000) return {"Meta de carboidratos deve ficar entre 0 e 1000g.", m};
        if (m.gorduras < 0 || m.gorduras > 500) return {"Meta de gorduras deve ficar entre 0 e 500g.", m};
        if (m.calorias < 800 || m.calorias > 8000) return {"Meta de calorias deve ficar entre 800 e 8000 kcal.", m};
        return {"", m};
    }

    static std::optional<string> cookie_value(const Request& req, const string& name) {
        auto it = req.cookies.find(name);
        if (it == req.cookies.end()) return std::nullopt;
        return it->second;
    }

    bool check_csrf(const Request& req, const string& expected) {
        auto form = util::parse_urlencoded(req.body);
        auto it = form.find("csrf_token");
        return it != form.end() && util::timing_safe_equal(it->second, expected);
    }

    Response route_login(const Request& req, std::optional<string> sid, const std::optional<Usuario>& current_user) {
        Session& sess = sessions_.ensure(sid);
        if (current_user) return redirect("/", sess.id);
        if (req.method == "GET") return html(pages_.render_login_form(sess.csrf), sess.id);
        if (req.method == "POST") {
            if (!check_csrf(req, sess.csrf)) return error_response(400, "CSRF inválido", "Atualize a página e tente novamente.", std::nullopt, sess.csrf, sess.id);
            auto form = util::parse_urlencoded(req.body);
            string email = util::lower(util::trim(form["email"]));
            string senha = form["senha"];
            auto u = user_store_.buscar_por_email(email);
            bool ok = u && password::check_hash(u->senha_hash, senha);
            if (!ok) return html(pages_.render_login_form(sess.csrf, "Email ou senha não conferem."), sess.id);
            sessions_.login(sess.id, u->id);
            string next = req.query.count("next") ? req.query.at("next") : "/";
            if (!safe_local_redirect(next)) next = "/";
            return redirect(next, sess.id);
        }
        return error_response(405, "Método não permitido", "Use GET ou POST.", std::nullopt, sess.csrf, sess.id);
    }

    Response route_cadastro(const Request& req, std::optional<string> sid, const std::optional<Usuario>& current_user) {
        Session& sess = sessions_.ensure(sid);
        if (current_user) return redirect("/", sess.id);
        if (req.method == "GET") return html(pages_.render_register_form(sess.csrf), sess.id);
        if (req.method == "POST") {
            if (!check_csrf(req, sess.csrf)) return error_response(400, "CSRF inválido", "Atualize a página e tente novamente.", std::nullopt, sess.csrf, sess.id);
            auto f = util::parse_urlencoded(req.body);
            string nome = util::trim(f["nome"]);
            string email = util::lower(util::trim(f["email"]));
            string senha = f["senha"];
            string conf = f["confirmacao"];
            string sexo = util::trim(f["sexo"]);
            string peso_s = util::trim(f["peso"]);
            string altura_s = util::trim(f["altura"]);
            string idade_s = util::trim(f["idade"]);
            string objetivo = util::trim(f["objetivo"]);

            auto erro = [&](const string& msg) {
                return html(pages_.render_register_form(sess.csrf, msg, nome, email, sexo, peso_s, altura_s, idade_s, objetivo), sess.id);
            };
            if (!valid_email(email)) return erro("Informe um email válido.");
            if (nome.size() < 2) return erro("Nome deve ter pelo menos 2 caracteres.");
            if (senha.size() < 8) return erro("A senha precisa ter pelo menos 8 caracteres.");
            if (senha != conf) return erro("As senhas digitadas não são iguais.");
            if (sexo != "M" && sexo != "F") return erro("Selecione o sexo biológico.");
            if (objetivo != "emagrecer" && objetivo != "manter" && objetivo != "massa") return erro("Selecione um objetivo válido.");
            if (peso_s.empty() || altura_s.empty() || idade_s.empty()) return erro("Preencha peso, altura e idade.");

            std::optional<double> peso;
            std::optional<int> altura;
            std::optional<int> idade;
            try {
                if (!peso_s.empty()) peso = std::stod(peso_s);
                if (!altura_s.empty()) altura = std::stoi(altura_s);
                if (!idade_s.empty()) idade = std::stoi(idade_s);
            } catch (...) {
                return erro("Dados físicos inválidos. Verifique peso, altura e idade.");
            }
            if (peso && (*peso < 30 || *peso > 300)) return erro("Peso fora do intervalo (30–300 kg).");
            if (altura && (*altura < 100 || *altura > 250)) return erro("Altura fora do intervalo (100–250 cm).");
            if (idade && (*idade < 10 || *idade > 100)) return erro("Idade fora do intervalo (10–100 anos).");

            std::optional<double> tmb;
            if (!sexo.empty() && peso && altura && idade) {
                double base = 10 * (*peso) + 6.25 * (*altura) - 5 * (*idade);
                tmb = std::round((base + (sexo == "M" ? 5 : -161)) * 10.0) / 10.0;
            }
            auto usuario = user_store_.criar(email, nome, password::generate_hash(senha), sexo, peso, altura, idade, objetivo, tmb);
            if (!usuario) return erro("Este email já está cadastrado.");

            MetaStore metas_iniciais(db_, usuario->id);
            metas_iniciais.save(PageRenderer::suggested_goals(*usuario, MetasDiarias{}));

            sessions_.login(sess.id, usuario->id);
            return redirect("/?metas_padrao=1", sess.id);
        }
        return error_response(405, "Método não permitido", "Use GET ou POST.", std::nullopt, sess.csrf, sess.id);
    }

    Response route_logout(const Request& req, std::optional<string> sid) {
        Session& sess = sessions_.ensure(sid);
        if (req.method == "POST") {
            if (!check_csrf(req, sess.csrf)) return error_response(400, "CSRF inválido", "Atualize a página e tente novamente.", std::nullopt, sess.csrf, sess.id);
            sessions_.logout(sess.id);
            return redirect("/login", sess.id);
        }
        return redirect("/login", sess.id);
    }

    Response route_edit_meal(const Request& req, Session& sess, const Usuario& user, RefeicaoStore& store) {
        int id = 0;
        if (req.method == "GET") {
            try { id = std::stoi(req.query.count("id") ? req.query.at("id") : "0"); } catch (...) { id = 0; }
            auto r = store.get(id);
            if (!r) return error_response(404, "Refeição não encontrada", "Não foi possível localizar essa refeição.", user, sess.csrf, sess.id);
            string redirect_url = req.query.count("redirect") ? req.query.at("redirect") : "/resumo?tipo=dia";
            if (!safe_local_redirect(redirect_url)) redirect_url = "/resumo?tipo=dia";
            return html(pages_.render_edit_meal(*r, user, sess.csrf, "", redirect_url), sess.id);
        }
        if (req.method == "POST") {
            auto f = util::parse_urlencoded(req.body);
            try { id = std::stoi(f["id"]); } catch (...) { id = 0; }
            auto r = store.get(id);
            if (!r) return error_response(404, "Refeição não encontrada", "Não foi possível localizar essa refeição.", user, sess.csrf, sess.id);
            string refe = util::trim(f["ref"]);
            string erro = validate_meal_text(refe);
            auto parsed = parse_macros_from_form(f);
            string redirect_url = f.count("redirect") ? f["redirect"] : "/resumo?tipo=dia";
            if (!safe_local_redirect(redirect_url)) redirect_url = "/resumo?tipo=dia";
            if (!erro.empty()) return html(pages_.render_edit_meal(*r, user, sess.csrf, erro, redirect_url), sess.id);
            if (!parsed.first.empty()) return html(pages_.render_edit_meal(*r, user, sess.csrf, parsed.first, redirect_url), sess.id);
            store.update(id, refe, parsed.second);
            return redirect(redirect_url, sess.id);
        }
        return error_response(405, "Método não permitido", "Use GET ou POST.", user, sess.csrf, sess.id);
    }

    Response route_perfil(const Request& req, Session& sess, const Usuario& user, MetaStore& metas_store, MetasDiarias metas) {
        if (req.method == "GET") return html(pages_.render_profile(user, metas, sess.csrf), sess.id);
        if (req.method == "POST") {
            auto f = util::parse_urlencoded(req.body);
            auto parsed = parse_metas_from_form(f);
            if (!parsed.first.empty()) return html(pages_.render_profile(user, metas, sess.csrf, parsed.first), sess.id);
            metas_store.save(parsed.second);
            return html(pages_.render_profile(user, parsed.second, sess.csrf, "", "Metas atualizadas."), sess.id);
        }
        return error_response(405, "Método não permitido", "Use GET ou POST.", user, sess.csrf, sess.id);
    }


    static string date_to_string(const std::tm& tmin) {
        char buf[16];
        std::tm copy = tmin;
        std::strftime(buf, sizeof(buf), "%Y-%m-%d", &copy);
        return buf;
    }

    static std::tm parse_date_tm(const string& data) {
        std::tm tm{};
        tm.tm_isdst = -1;
        if (data.size() >= 10) {
            tm.tm_year = std::stoi(data.substr(0, 4)) - 1900;
            tm.tm_mon = std::stoi(data.substr(5, 2)) - 1;
            tm.tm_mday = std::stoi(data.substr(8, 2));
        } else {
            std::time_t now = std::time(nullptr);
            localtime_r(&now, &tm);
        }
        std::mktime(&tm);
        return tm;
    }

    static string add_days(const string& data, int days) {
        std::tm tm = parse_date_tm(data);
        std::time_t tt = std::mktime(&tm);
        tt += static_cast<time_t>(days) * 24 * 60 * 60;
        std::tm out{};
        localtime_r(&tt, &out);
        return date_to_string(out);
    }

    static int days_between_inclusive(const string& inicio, const string& fim) {
        std::tm a = parse_date_tm(inicio);
        std::tm b = parse_date_tm(fim);
        std::time_t ta = std::mktime(&a);
        std::time_t tb = std::mktime(&b);
        if (tb < ta) std::swap(ta, tb);
        int dias = static_cast<int>((tb - ta) / (24 * 60 * 60)) + 1;
        return std::max(1, dias);
    }

    static PeriodStats compute_period_stats(const std::vector<RefeicaoExport>& rows, const string& inicio, const string& fim) {
        PeriodStats stats;
        stats.refeicoes = static_cast<int>(rows.size());
        stats.dias = days_between_inclusive(inicio, fim);

        std::map<string, double> calorias_por_dia;
        double total = 0.0;
        for (const auto& row : rows) {
            calorias_por_dia[row.data] += row.refeicao.calorias;
            total += row.refeicao.calorias;
        }

        stats.media_calorias_dia = stats.dias > 0 ? total / stats.dias : total;

        bool first = true;
        for (const auto& kv : calorias_por_dia) {
            if (first || kv.second > stats.maior_calorias) {
                stats.maior_data = kv.first;
                stats.maior_calorias = kv.second;
            }
            if (first || kv.second < stats.menor_calorias) {
                stats.menor_data = kv.first;
                stats.menor_calorias = kv.second;
            }
            first = false;
        }

        return stats;
    }

    static PeriodoResumo resolve_period(const Request& req) {
        string tipo = req.query.count("tipo") ? req.query.at("tipo") : "personalizado";
        string inicio = req.query.count("inicio") ? req.query.at("inicio") : util::now_date();
        string fim = req.query.count("fim") ? req.query.at("fim") : inicio;
        if (!valid_date(inicio)) inicio = util::now_date();
        if (!valid_date(fim)) fim = inicio;

        if (tipo == "dia") {
            fim = inicio;
            return {"dia", "Resumo diário", inicio, fim};
        }

        if (tipo == "semana") {
            std::tm tm = parse_date_tm(inicio);
            int wday = tm.tm_wday; // domingo=0
            int offset = (wday == 0) ? -6 : 1 - wday; // segunda-feira
            string ini = add_days(inicio, offset);
            string end = add_days(ini, 6);
            return {"semana", "Resumo semanal", ini, end};
        }

        if (tipo == "mes") {
            std::tm tm = parse_date_tm(inicio);
            tm.tm_mday = 1;
            std::mktime(&tm);
            string ini = date_to_string(tm);
            tm.tm_mon += 1;
            tm.tm_mday = 0;
            std::mktime(&tm);
            string end = date_to_string(tm);
            return {"mes", "Resumo mensal", ini, end};
        }

        if (fim < inicio) std::swap(inicio, fim);
        return {"personalizado", "Recorte personalizado", inicio, fim};
    }

    Response route_resumo(const Request& req, Session& sess, const Usuario& user, RefeicaoStore& store, const MetasDiarias& metas) {
        if (req.method != "GET") return error_response(405, "Método não permitido", "Use GET.", user, sess.csrf, sess.id);
        PeriodoResumo p = resolve_period(req);
        auto rows = store.list_between(p.inicio, p.fim);
        Macros totais = store.totals_between(p.inicio, p.fim);
        PeriodStats stats = compute_period_stats(rows, p.inicio, p.fim);
        return html(pages_.render_period_summary(p.tipo, p.titulo, p.inicio, p.fim, totais, metas, stats, rows, user, sess.csrf), sess.id);
    }

    Response route_exportar(const Request& req, Session& sess, const Usuario& user, RefeicaoStore& store) {
        string inicio = req.query.count("inicio") ? req.query.at("inicio") : util::now_date();
        string fim = req.query.count("fim") ? req.query.at("fim") : inicio;
        if (!valid_date(inicio)) inicio = util::now_date();
        if (!valid_date(fim)) fim = inicio;

        string download = req.query.count("download") ? req.query.at("download") : "";
        if (download.empty()) return html(pages_.render_export_form(user, sess.csrf, inicio, fim), sess.id);

        PeriodoResumo p = resolve_period(req);
        auto rows = store.list_between(p.inicio, p.fim);

        Response r;
        r.status = 200;
        r.content_type = "text/csv; charset=utf-8";
        r.body = build_csv(rows, p);
        string filename = "easytracker_" + p.tipo + "_" + p.inicio + "_a_" + p.fim + ".csv";
        r.headers["Content-Disposition"] = "attachment; filename=\"" + filename + "\"";
        set_cookie(r, sess.id);
        return r;
    }

    static string build_csv(const std::vector<RefeicaoExport>& rows, const PeriodoResumo& periodo) {
        std::ostringstream ss;
        ss << "tipo_recorte;data;horario;refeicao;proteinas_g;carboidratos_g;gorduras_g;calorias_kcal\n";

        Macros total;
        for (const auto& row : rows) {
            total.proteinas += row.refeicao.proteinas;
            total.carboidratos += row.refeicao.carboidratos;
            total.gorduras += row.refeicao.gorduras;
            total.calorias += row.refeicao.calorias;

            ss << periodo.tipo << ";" << row.data << ";" << row.refeicao.horario << ";\"" << csv_escape(row.refeicao.texto) << "\";"
               << row.refeicao.proteinas << ";" << row.refeicao.carboidratos << ";"
               << row.refeicao.gorduras << ";" << row.refeicao.calorias << "\n";
        }

        ss << "TOTAL;" << periodo.inicio << " a " << periodo.fim << ";;\"Total do período\";"
           << total.proteinas << ";" << total.carboidratos << ";"
           << total.gorduras << ";" << total.calorias << "\n";

        return ss.str();
    }

    static string csv_escape(string s) {
        util::replace_all(s, "\"", "\"\"");
        return s;
    }

    Response serve_static(const string& path) {
        string rel = path.substr(string("/static/").size());
        if (rel.find("..") != string::npos) return Response{403, "text/plain; charset=utf-8", "forbidden", {}};
        string full = util::join_path(static_dir_, rel);
        string body = util::read_file(full, true);
        if (body.empty()) return Response{404, "text/plain; charset=utf-8", "not found", {}};
        Response r;
        r.status = 200;
        r.content_type = util::mime_for(full);
        r.body = std::move(body);
        return r;
    }

    Response html(const string& body, const string& sid) {
        Response r;
        r.status = 200;
        r.content_type = "text/html; charset=utf-8";
        r.body = body;
        set_cookie(r, sid);
        return r;
    }

    Response redirect(const string& location, const string& sid = "") {
        string safe_location = safe_local_redirect(location) ? location : "/";
        Response r;
        r.status = 302;
        r.content_type = "text/html; charset=utf-8";
        r.body = "<html><body>Redirecting to <a href=\"" + util::html_escape(safe_location) + "\">" + util::html_escape(safe_location) + "</a></body></html>";
        r.headers["Location"] = safe_location;
        if (!sid.empty()) set_cookie(r, sid);
        return r;
    }

    Response redirect_login(const string& path) {
        return redirect("/login?next=" + util::url_encode(path));
    }

    Response error_response(int status, const string& titulo, const string& msg, const std::optional<Usuario>& user, const string& csrf, const string& sid = "") {
        Response r;
        r.status = status;
        r.content_type = "text/html; charset=utf-8";
        r.body = pages_.render_error(titulo, msg, user, csrf);
        if (!sid.empty()) set_cookie(r, sid);
        return r;
    }

    void set_cookie(Response& r, const string& sid) {
        if (sid.empty()) return;
        r.headers["Set-Cookie"] = "ETSESSION=" + sid + "; Path=/; Max-Age=2592000; HttpOnly; SameSite=Lax";
    }

    Database& db_;
    SessionManager& sessions_;
    NutricaoAIService& ai_;
    PageRenderer& pages_;
    UsuarioStore user_store_;
    string static_dir_;
};

class HttpServer {
public:
    HttpServer(int port, EasyTrackerApp& app) : port_(port), app_(app) {}

    void run() {
        int server_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (server_fd < 0) throw std::runtime_error("socket() falhou");
        int opt = 1;
        setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(static_cast<uint16_t>(port_));
        if (bind(server_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
            string e = std::strerror(errno);
            close(server_fd);
            throw std::runtime_error("bind() falhou: " + e);
        }
        if (listen(server_fd, 64) < 0) {
            close(server_fd);
            throw std::runtime_error("listen() falhou");
        }
        std::cout << "EasyTracker C++ rodando em http://127.0.0.1:" << port_ << "\n";
        while (true) {
            int client = accept(server_fd, nullptr, nullptr);
            if (client < 0) continue;
            std::thread(&HttpServer::handle_client, this, client).detach();
        }
    }

private:
    static std::map<string, string> parse_cookies(const string& header) {
        std::map<string, string> out;
        size_t pos = 0;
        while (pos < header.size()) {
            size_t semi = header.find(';', pos);
            string part = header.substr(pos, semi == string::npos ? string::npos : semi - pos);
            size_t eq = part.find('=');
            if (eq != string::npos) {
                string k = util::trim(part.substr(0, eq));
                string v = util::trim(part.substr(eq + 1));
                out[k] = v;
            }
            if (semi == string::npos) break;
            pos = semi + 1;
        }
        return out;
    }

    static Request parse_request(const string& raw) {
        Request req;
        size_t header_end = raw.find("\r\n\r\n");
        string head = raw.substr(0, header_end);
        req.body = header_end == string::npos ? "" : raw.substr(header_end + 4);
        std::istringstream ss(head);
        string line;
        if (!std::getline(ss, line)) return req;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream first(line);
        string uri, version;
        first >> req.method >> uri >> version;
        size_t q = uri.find('?');
        req.path = util::url_decode(q == string::npos ? uri : uri.substr(0, q));
        req.query_string = q == string::npos ? "" : uri.substr(q + 1);
        req.query = util::parse_urlencoded(req.query_string);
        while (std::getline(ss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t c = line.find(':');
            if (c == string::npos) continue;
            string k = util::lower(util::trim(line.substr(0, c)));
            string v = util::trim(line.substr(c + 1));
            req.headers[k] = v;
        }
        auto it = req.headers.find("cookie");
        if (it != req.headers.end()) req.cookies = parse_cookies(it->second);
        return req;
    }

    static string status_text(int code) {
        switch (code) {
            case 200: return "OK";
            case 302: return "Found";
            case 400: return "Bad Request";
            case 403: return "Forbidden";
            case 404: return "Not Found";
            case 405: return "Method Not Allowed";
            case 502: return "Bad Gateway";
            case 503: return "Service Unavailable";
            case 500: return "Internal Server Error";
            default: return "OK";
        }
    }

    static void send_response(int client, const Response& r) {
        std::ostringstream head;
        head << "HTTP/1.1 " << r.status << " " << status_text(r.status) << "\r\n";
        head << "Content-Type: " << r.content_type << "\r\n";
        head << "Content-Length: " << r.body.size() << "\r\n";
        head << "Connection: close\r\n";
        for (const auto& [k, v] : r.headers) head << k << ": " << v << "\r\n";
        head << "\r\n";
        string h = head.str();
        ::send(client, h.data(), h.size(), 0);
        size_t sent = 0;
        while (sent < r.body.size()) {
            ssize_t n = ::send(client, r.body.data() + sent, r.body.size() - sent, 0);
            if (n <= 0) break;
            sent += static_cast<size_t>(n);
        }
    }

    void handle_client(int client) {
        try {
            string data;
            char buf[8192];
            size_t header_end = string::npos;
            while ((header_end = data.find("\r\n\r\n")) == string::npos) {
                ssize_t n = recv(client, buf, sizeof(buf), 0);
                if (n <= 0) { close(client); return; }
                data.append(buf, n);
                if (data.size() > 1024 * 1024) break;
            }
            size_t content_length = 0;
            if (header_end != string::npos) {
                string head = data.substr(0, header_end);
                std::istringstream ss(head);
                string line;
                std::getline(ss, line);
                while (std::getline(ss, line)) {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    size_t c = line.find(':');
                    if (c == string::npos) continue;
                    string k = util::lower(util::trim(line.substr(0, c)));
                    if (k == "content-length") content_length = static_cast<size_t>(std::stoul(util::trim(line.substr(c + 1))));
                }
                while (data.size() < header_end + 4 + content_length) {
                    ssize_t n = recv(client, buf, sizeof(buf), 0);
                    if (n <= 0) break;
                    data.append(buf, n);
                }
            }
            Request req = parse_request(data);
            Response resp = app_.handle(req);
            send_response(client, resp);
        } catch (const std::exception& e) {
            Response r;
            r.status = 500;
            r.content_type = "text/plain; charset=utf-8";
            r.body = string("Erro interno: ") + e.what();
            send_response(client, r);
        }
        close(client);
    }

    int port_;
    EasyTrackerApp& app_;
};
