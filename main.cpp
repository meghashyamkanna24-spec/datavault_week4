#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

using Record = std::map<std::string, std::string>;
using Rows = std::vector<Record>;
using ValueIndex = std::unordered_map<std::string, std::vector<std::size_t>>;
using Indexes = std::unordered_map<std::string, ValueIndex>;

struct Command {
    enum class Type { Insert, SelectAll, SelectWhere, UpdateWhere, DeleteWhere, Index, Generate, Benchmark, CreateTable, UseTable, ShowTables, Help, Quit, Invalid };
    Type type = Type::Invalid;
    Record fields;
    std::string whereField, whereValue, setField, setValue, tableName, error;
    std::size_t count = 0;
};

// ---- Command parsing ----

std::string upper(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return value;
}

std::vector<std::string> split(const std::string& line) {
    std::istringstream stream(line);
    std::vector<std::string> tokens;
    std::string token;
    while (stream >> token) tokens.push_back(token);
    return tokens;
}

bool parsePair(const std::string& token, std::string& key, std::string& value) {
    const auto pos = token.find('=');
    if (pos == std::string::npos || pos == 0 || pos == token.size() - 1) return false;
    key = token.substr(0, pos);
    value = token.substr(pos + 1);
    return key.find(';') == std::string::npos && value.find(';') == std::string::npos;
}

Command parseCommand(const std::vector<std::string>& t) {
    Command c;
    if (t.empty()) return c;
    const std::string op = upper(t[0]);
    if (op == "HELP" && t.size() == 1) { c.type = Command::Type::Help; return c; }
    if (op == "QUIT" && t.size() == 1) { c.type = Command::Type::Quit; return c; }
    if ((op == "CREATE" || op == "USE") && t.size() == 3 && upper(t[1]) == "TABLE") {
        c.type = op == "CREATE" ? Command::Type::CreateTable : Command::Type::UseTable;
        c.tableName = t[2];
        return c;
    }
    if (op == "SHOW" && t.size() == 2 && upper(t[1]) == "TABLES") { c.type = Command::Type::ShowTables; return c; }
    if (op == "INDEX" && t.size() == 2) { c.type = Command::Type::Index; c.setField = t[1]; return c; }
    if (op == "GENERATE" && t.size() == 2) {
        // Digits only: stoull would silently turn "-1" into a huge number.
        if (t[1].size() <= 7 && t[1].find_first_not_of("0123456789") == std::string::npos) {
            c.count = std::stoull(t[1]);
            c.type = Command::Type::Generate;
        } else {
            c.error = "Usage: GENERATE number_of_records (up to 9999999)";
        }
        return c;
    }
    if (op == "INSERT") {
        if (t.size() < 2) { c.error = "Usage: INSERT key=value [key=value ...]"; return c; }
        for (std::size_t i = 1; i < t.size(); ++i) {
            std::string k, v;
            if (!parsePair(t[i], k, v)) { c.error = "Invalid field '" + t[i] + "'. Use key=value."; return c; }
            c.fields[k] = v;
        }
        c.type = Command::Type::Insert; return c;
    }
    if (op == "SELECT") {
        if (t.size() == 2 && upper(t[1]) == "ALL") { c.type = Command::Type::SelectAll; return c; }
        if (t.size() == 3 && upper(t[1]) == "WHERE" && parsePair(t[2], c.whereField, c.whereValue)) { c.type = Command::Type::SelectWhere; return c; }
        c.error = "Usage: SELECT ALL | SELECT WHERE field=value"; return c;
    }
    if (op == "DELETE" && t.size() == 3 && upper(t[1]) == "WHERE" && parsePair(t[2], c.whereField, c.whereValue)) {
        c.type = Command::Type::DeleteWhere; return c;
    }
    if (op == "UPDATE" && t.size() == 5 && upper(t[1]) == "WHERE" && upper(t[3]) == "SET" &&
        parsePair(t[2], c.whereField, c.whereValue) && parsePair(t[4], c.setField, c.setValue)) {
        c.type = Command::Type::UpdateWhere; return c;
    }
    if (op == "BENCHMARK" && t.size() == 3 && upper(t[1]) == "WHERE" && parsePair(t[2], c.whereField, c.whereValue)) {
        c.type = Command::Type::Benchmark; return c;
    }
    c.error = "Unknown command or invalid syntax. Type HELP for commands.";
    return c;
}

// ---- Records and tables ----

void printRecords(const Rows& records) {
    if (records.empty()) { std::cout << "No matching records found.\n"; return; }
    std::vector<std::string> columns;
    for (const auto& r : records) for (const auto& f : r)
        if (std::find(columns.begin(), columns.end(), f.first) == columns.end()) columns.push_back(f.first);
    std::sort(columns.begin(), columns.end());
    std::vector<std::size_t> widths(columns.size());
    for (std::size_t i = 0; i < columns.size(); ++i) widths[i] = columns[i].size();
    for (const auto& r : records) for (std::size_t i = 0; i < columns.size(); ++i) {
        auto it = r.find(columns[i]); if (it != r.end()) widths[i] = std::max(widths[i], it->second.size());
    }
    auto border = [&]() { std::cout << '+'; for (auto w : widths) std::cout << std::string(w + 2, '-') << '+'; std::cout << '\n'; };
    border(); std::cout << '|';
    for (std::size_t i = 0; i < columns.size(); ++i) std::cout << ' ' << std::left << std::setw(static_cast<int>(widths[i])) << columns[i] << " |";
    std::cout << '\n'; border();
    for (const auto& r : records) {
        std::cout << '|';
        for (std::size_t i = 0; i < columns.size(); ++i) {
            auto it = r.find(columns[i]); const std::string value = it == r.end() ? "" : it->second;
            std::cout << ' ' << std::left << std::setw(static_cast<int>(widths[i])) << value << " |";
        }
        std::cout << '\n';
    }
    border(); std::cout << records.size() << " record(s) found.\n";
}

bool matches(const Record& r, const std::string& field, const std::string& value) {
    auto it = r.find(field); return it != r.end() && it->second == value;
}

// A table owns its rows and one hash index per indexed field.
class Table {
public:
    void insert(const Record& record) {
        const std::size_t position = rows_.size();
        rows_.push_back(record);
        for (auto& item : indexes_) {
            auto it = record.find(item.first);
            if (it != record.end()) item.second[it->second].push_back(position);
        }
    }

    void createIndex(const std::string& field) {
        ValueIndex valueIndex;
        for (std::size_t i = 0; i < rows_.size(); ++i) {
            auto it = rows_[i].find(field);
            if (it != rows_[i].end()) valueIndex[it->second].push_back(i);
        }
        indexes_[field] = std::move(valueIndex);
    }

    // Uses the field's index if there is one, otherwise scans.
    std::vector<std::size_t> findPositions(const std::string& field, const std::string& value) const {
        auto indexIt = indexes_.find(field);
        if (indexIt == indexes_.end()) return scanPositions(field, value);
        auto valueIt = indexIt->second.find(value);
        if (valueIt == indexIt->second.end()) return {};
        return valueIt->second;
    }

    std::vector<std::size_t> scanPositions(const std::string& field, const std::string& value) const {
        std::vector<std::size_t> found;
        for (std::size_t i = 0; i < rows_.size(); ++i)
            if (matches(rows_[i], field, value)) found.push_back(i);
        return found;
    }

    Rows select(const std::string& field, const std::string& value) const {
        Rows found;
        for (auto position : findPositions(field, value)) found.push_back(rows_[position]);
        return found;
    }

    std::size_t update(const std::string& whereField, const std::string& whereValue,
                       const std::string& setField, const std::string& setValue) {
        // findPositions returns a copy, so rebuilding indexes below is safe.
        const auto positions = findPositions(whereField, whereValue);
        for (auto position : positions) rows_[position][setField] = setValue;
        rebuildIndexes();
        return positions.size();
    }

    std::size_t erase(const std::string& field, const std::string& value) {
        std::vector<bool> remove(rows_.size(), false);
        for (auto position : findPositions(field, value)) remove[position] = true;
        Rows kept;
        kept.reserve(rows_.size());
        for (std::size_t i = 0; i < rows_.size(); ++i)
            if (!remove[i]) kept.push_back(std::move(rows_[i]));
        const std::size_t deleted = rows_.size() - kept.size();
        rows_.swap(kept);
        rebuildIndexes();  // surviving rows have moved to new positions
        return deleted;
    }

    bool hasIndex(const std::string& field) const { return indexes_.count(field) != 0; }
    const Rows& rows() const { return rows_; }
    const Indexes& indexes() const { return indexes_; }

private:
    void rebuildIndexes() {
        std::vector<std::string> fields;
        for (const auto& item : indexes_) fields.push_back(item.first);
        for (const auto& field : fields) createIndex(field);
    }

    Rows rows_;
    Indexes indexes_;
};

using Database = std::map<std::string, Table>;

bool validTableName(const std::string& name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_';
    });
}

// ---- Persistence ----

// Writes to a temporary file first, so a failed write keeps the old data.
bool saveDatabase(const Database& db, const std::string& path) {
    const std::string tempPath = path + ".tmp";
    {
        std::ofstream file(tempPath);
        for (const auto& entry : db) {
            file << "#TABLE " << entry.first << '\n';
            for (const auto& item : entry.second.indexes()) file << "#INDEX " << item.first << '\n';
            for (const auto& record : entry.second.rows()) {
                bool first = true;
                for (const auto& field : record) {
                    if (!first) file << ';';
                    file << field.first << '=' << field.second;
                    first = false;
                }
                file << '\n';
            }
        }
        file.flush();
        if (!file) return false;
    }
    if (std::rename(tempPath.c_str(), path.c_str()) == 0) return true;
    std::remove(path.c_str());  // Windows cannot rename over an existing file
    return std::rename(tempPath.c_str(), path.c_str()) == 0;
}

// Returns false and leaves db unchanged if the file is malformed.
// A Week 3 file has no #TABLE lines: its records go into "default" and its
// indexed fields are read from legacyIndexPath.
// Marker lines contain a space, which a record line never does.
bool loadDatabase(Database& db, const std::string& path, const std::string& legacyIndexPath) {
    Database loaded;
    loaded["default"];
    std::map<std::string, std::vector<std::string>> indexFields;
    std::ifstream file(path);
    std::string line, current = "default";
    bool legacy = true;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.rfind("#TABLE ", 0) == 0) {
            current = line.substr(7);
            if (!validTableName(current)) return false;
            loaded[current];
            legacy = false;
        } else if (line.rfind("#INDEX ", 0) == 0) {
            indexFields[current].push_back(line.substr(7));
        } else {
            Record record;
            std::stringstream row(line);
            std::string item;
            while (std::getline(row, item, ';')) {
                std::string key, value;
                if (!parsePair(item, key, value)) return false;
                record[key] = value;
            }
            loaded[current].insert(record);
        }
    }
    if (legacy && file.is_open()) {
        std::ifstream indexFile(legacyIndexPath);
        while (std::getline(indexFile, line))
            if (!line.empty()) indexFields["default"].push_back(line);
    }
    // Index contents are never stored; rebuild them from the loaded rows.
    for (const auto& entry : indexFields)
        for (const auto& field : entry.second) loaded[entry.first].createIndex(field);
    db = std::move(loaded);
    return true;
}

// ---- Benchmark and tests ----

void benchmark(const Table& table, const std::string& field, const std::string& value) {
    using Clock = std::chrono::steady_clock;
    const int runs = 100;  // one lookup is too quick to time on its own
    volatile std::size_t sink = 0;  // stops the compiler removing the loops
    const auto startScan = Clock::now();
    for (int i = 0; i < runs; ++i) sink = table.scanPositions(field, value).size();
    const auto startFind = Clock::now();
    for (int i = 0; i < runs; ++i) sink = table.findPositions(field, value).size();
    const auto end = Clock::now();
    const std::chrono::duration<double, std::micro> scan = startFind - startScan, find = end - startFind;
    std::cout << "Matches: " << sink << " (average of " << runs << " runs)\n" << std::fixed << std::setprecision(2)
              << "Linear scan:    " << scan.count() / runs << " microseconds\n";
    if (!table.hasIndex(field)) {
        std::cout << "No index on '" << field << "'. Run INDEX " << field << " and benchmark again.\n";
        return;
    }
    std::cout << "Indexed lookup: " << find.count() / runs << " microseconds\n"
              << "Index correctness: "
              << (table.findPositions(field, value) == table.scanPositions(field, value) ? "PASS" : "FAIL") << '\n';
}

Table sampleTable() {
    Table table;
    table.insert({{"name", "Asha"}, {"city", "Guntur"}});
    table.insert({{"name", "Rahul"}, {"city", "Vijayawada"}});
    table.insert({{"name", "Meena"}, {"city", "Guntur"}});
    return table;
}

bool testInsert() {
    Table table = sampleTable();
    table.createIndex("name");
    table.insert({{"name", "Kiran"}});
    return table.rows().size() == 4 && table.findPositions("name", "Kiran") == std::vector<std::size_t>{3};
}

bool testWhere() {
    const Table table = sampleTable();
    return table.select("city", "Guntur").size() == 2 && table.select("city", "Delhi").empty() &&
           table.select("age", "21").empty();
}

bool testUpdate() {
    Table table = sampleTable();
    table.createIndex("city");
    return table.update("name", "Asha", "city", "Tirupati") == 1 &&
           table.select("city", "Tirupati").size() == 1 && table.select("city", "Guntur").size() == 1;
}

bool testDelete() {
    Table table = sampleTable();
    table.createIndex("name");
    return table.erase("name", "Asha") == 1 && table.rows().size() == 2 &&
           table.select("name", "Asha").empty() &&
           table.findPositions("name", "Meena") == std::vector<std::size_t>{1};
}

bool testIndexedLookup() {
    Table table;
    table.createIndex("group");
    for (int i = 0; i < 300; ++i)
        table.insert({{"id", std::to_string(i)}, {"group", std::to_string(i % 7)}});
    table.erase("group", "3");
    table.update("group", "4", "group", "5");
    for (int g = 0; g < 8; ++g) {
        const std::string value = std::to_string(g);
        if (table.findPositions("group", value) != table.scanPositions("group", value)) return false;
    }
    return true;
}

bool testSaveLoad() {
    const std::string path = "datavault_test.db";
    Database db, restored;
    db["students"] = sampleTable();
    db["students"].createIndex("name");
    db["courses"].insert({{"title", "DSA"}});
    db["empty"];
    const bool ok = saveDatabase(db, path) && loadDatabase(restored, path, "") &&
                    restored["students"].rows() == db["students"].rows() &&
                    restored["students"].hasIndex("name") &&
                    restored["courses"].rows() == db["courses"].rows() &&
                    !restored["courses"].hasIndex("name") &&
                    restored.count("empty") == 1 && restored["empty"].rows().empty();
    std::remove(path.c_str());
    return ok;
}

int runTests() {
    const std::pair<const char*, bool (*)()> tests[] = {
        {"insert", testInsert}, {"where filtering", testWhere}, {"update", testUpdate},
        {"delete", testDelete}, {"indexed lookup", testIndexedLookup}, {"multi-table save/load", testSaveLoad}};
    int failed = 0;
    for (const auto& test : tests) {
        const bool ok = test.second();
        std::cout << (ok ? "PASS  " : "FAIL  ") << test.first << '\n';
        if (!ok) ++failed;
    }
    return failed == 0 ? 0 : 1;
}

// ---- Command-line interface ----

void showHelp() {
    std::cout << "\nCommands:\n"
              << "  CREATE TABLE name\n  USE TABLE name\n  SHOW TABLES\n"
              << "  INSERT key=value [key=value ...]\n  SELECT ALL\n  SELECT WHERE field=value\n"
              << "  UPDATE WHERE field=value SET field2=value2\n  DELETE WHERE field=value\n"
              << "  INDEX field\n  GENERATE number_of_records\n  BENCHMARK WHERE field=value\n  HELP\n  QUIT\n";
}

int main(int argc, char* argv[]) {
    if (argc > 1 && std::string(argv[1]) == "--test") return runTests();

    const std::string savePath = "datavault.db", legacyIndexPath = "datavault.index";
    Database db;
    if (!loadDatabase(db, savePath, legacyIndexPath)) {
        std::cout << "Error: " << savePath << " is malformed. Fix or move it, then restart.\n";
        return 1;
    }
    auto save = [&]() {
        if (saveDatabase(db, savePath)) std::cout << "Saved " << db.size() << " table(s) to " << savePath << ".\n";
        else std::cout << "Warning: Could not save data to " << savePath << ".\n";
    };

    std::cout << "====================================\n       DataVault - Mini Database\n====================================\n"
              << "Loaded " << db.size() << " table(s). Type HELP to see available commands.\n";
    std::string line, current = "default";
    while (true) {
        std::cout << "\ndatavault:" << current << "> ";
        if (!std::getline(std::cin, line)) { save(); break; }
        const Command c = parseCommand(split(line));
        if (!c.error.empty()) { std::cout << "Error: " << c.error << '\n'; continue; }
        Table& table = db[current];
        switch (c.type) {
            case Command::Type::CreateTable:
                if (!validTableName(c.tableName)) std::cout << "Error: Use only letters, digits and _ in table names.\n";
                else if (db.count(c.tableName)) std::cout << "Error: Table '" << c.tableName << "' already exists.\n";
                else { db[c.tableName]; std::cout << "Table '" << c.tableName << "' created.\n"; }
                break;
            case Command::Type::UseTable:
                if (!db.count(c.tableName)) std::cout << "Error: No table named '" << c.tableName << "'.\n";
                else { current = c.tableName; std::cout << "Now using '" << current << "'.\n"; }
                break;
            case Command::Type::ShowTables:
                for (const auto& entry : db) std::cout << entry.first << " (" << entry.second.rows().size() << " record(s))\n";
                break;
            case Command::Type::Insert:
                table.insert(c.fields);
                std::cout << "Record inserted successfully.\n";
                break;
            case Command::Type::SelectAll: printRecords(table.rows()); break;
            case Command::Type::SelectWhere: printRecords(table.select(c.whereField, c.whereValue)); break;
            case Command::Type::UpdateWhere:
                std::cout << table.update(c.whereField, c.whereValue, c.setField, c.setValue) << " record(s) updated.\n";
                break;
            case Command::Type::DeleteWhere:
                std::cout << table.erase(c.whereField, c.whereValue) << " record(s) deleted.\n";
                break;
            case Command::Type::Index:
                table.createIndex(c.setField);
                std::cout << "Index created on field '" << c.setField << "' for " << table.rows().size() << " record(s).\n";
                break;
            case Command::Type::Generate:
                for (std::size_t i = 0; i < c.count; ++i)
                    table.insert({{"name", "Student" + std::to_string(i)}, {"id", std::to_string(i)}});
                std::cout << c.count << " test record(s) generated. Total records: " << table.rows().size() << ".\n";
                break;
            case Command::Type::Benchmark: benchmark(table, c.whereField, c.whereValue); break;
            case Command::Type::Help: showHelp(); break;
            case Command::Type::Quit:
                save();
                std::cout << "Goodbye! DataVault closed.\n";
                return 0;
            case Command::Type::Invalid: break;
        }
    }
    return 0;
}
