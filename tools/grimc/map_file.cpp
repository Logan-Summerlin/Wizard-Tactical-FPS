// .map source files: the parser and the writer (see map_file.h).
#include "tools/grimc/map_file.h"

#include <ranges>

namespace grimc {

namespace {

struct Tok {
    std::string_view text;
    size_t begin = 0;  // byte offset in the source
    size_t end = 0;
    int line = 0;
    bool quoted = false;
    bool is(std::string_view s) const { return !quoted && text == s; }
};

// Whitespace-separated words, "quoted strings", and the single-character
// tokens ( ) [ ]. Braces are tokens only when they stand alone, which keeps
// '{grate1' a texture name. '//' starts a comment at the start of a token.
class Lexer {
public:
    Lexer(std::string_view text, const std::string& source) : text_(text), source_(source) {}

    bool next(Tok& out) {
        if (has_peek_) {
            has_peek_ = false;
            out = peek_;
            return peek_ok_;
        }
        return lex(out);
    }
    bool peek(Tok& out) {
        if (!has_peek_) {
            peek_ok_ = lex(peek_);
            has_peek_ = true;
        }
        out = peek_;
        return peek_ok_;
    }
    [[noreturn]] void error(int line, const std::string& what) const {
        fail("%s:%d: %s", source_.c_str(), line, what.c_str());
    }
    int line() const { return line_; }
    std::string_view text() const { return text_; }

private:
    bool lex(Tok& out) {
        const size_t n = text_.size();
        for (;;) {
            while (pos_ < n &&
                   (text_[pos_] == ' ' || text_[pos_] == '\t' || text_[pos_] == '\r' || text_[pos_] == '\n')) {
                if (text_[pos_] == '\n') ++line_;
                ++pos_;
            }
            if (pos_ + 1 < n && text_[pos_] == '/' && text_[pos_ + 1] == '/') {
                while (pos_ < n && text_[pos_] != '\n') ++pos_;
                continue;
            }
            break;
        }
        if (pos_ >= n) return false;
        out = Tok{};
        out.line = line_;
        out.begin = pos_;
        const char c = text_[pos_];
        if (c == '"') {
            const size_t start = ++pos_;
            while (pos_ < n && text_[pos_] != '"') {
                if (text_[pos_] == '\n') error(out.line, "newline in quoted string");
                ++pos_;
            }
            if (pos_ >= n) error(out.line, "unterminated quoted string");
            out.text = text_.substr(start, pos_ - start);
            out.quoted = true;
            ++pos_;
        } else if (c == '(' || c == ')' || c == '[' || c == ']') {
            out.text = text_.substr(pos_, 1);
            ++pos_;
        } else {
            const size_t start = pos_;
            while (pos_ < n) {
                const char d = text_[pos_];
                if (d == ' ' || d == '\t' || d == '\r' || d == '\n' || d == '"' || d == '(' || d == ')' || d == '[' ||
                    d == ']')
                    break;
                ++pos_;
            }
            out.text = text_.substr(start, pos_ - start);
        }
        out.end = pos_;
        return true;
    }

    std::string_view text_;
    const std::string& source_;
    size_t pos_ = 0;
    int line_ = 1;
    bool has_peek_ = false;
    bool peek_ok_ = false;
    Tok peek_;
};

double expect_number(Lexer& lx, const char* what) {
    Tok t;
    if (!lx.next(t)) lx.error(lx.line(), std::string("unexpected end of file, expected ") + what);
    double v = 0;
    if (t.quoted || !parse_double(t.text, &v)) {
        lx.error(t.line, format("expected %s, got '%.*s'", what, static_cast<int>(t.text.size()), t.text.data()));
    }
    return v;
}

void expect_token(Lexer& lx, std::string_view s) {
    Tok t;
    if (!lx.next(t))
        lx.error(lx.line(), format("unexpected end of file, expected '%.*s'", static_cast<int>(s.size()), s.data()));
    if (!t.is(s)) {
        lx.error(t.line, format("expected '%.*s', got '%.*s'", static_cast<int>(s.size()), s.data(),
                                static_cast<int>(t.text.size()), t.text.data()));
    }
}

MapFace parse_face(Lexer& lx, const Tok& open) {
    MapFace f;
    f.line = open.line;
    for (int i = 0; i < 3; ++i) {
        if (i > 0) expect_token(lx, "(");
        Tok first;
        lx.peek(first);
        const size_t text_begin = first.begin;
        f.points[i].x = expect_number(lx, "a point coordinate");
        f.points[i].y = expect_number(lx, "a point coordinate");
        Tok last;
        lx.peek(last);
        f.points[i].z = expect_number(lx, "a point coordinate");
        f.point_text[i] = std::string(trim_view(lx.text().substr(text_begin, last.end - text_begin)));
        expect_token(lx, ")");
    }
    Tok tex;
    if (!lx.next(tex)) lx.error(open.line, "face without a texture name");
    if (!tex.quoted && (tex.text == "(" || tex.text == "[" || tex.text == "{" || tex.text == "}")) {
        lx.error(tex.line, "face without a texture name");
    }
    if (tex.line != open.line) lx.error(tex.line, "texture name must be on the face's line");
    f.texture = std::string(tex.text);

    // Everything else on the same line belongs to the face.
    const size_t tail_begin = tex.end;  // Tok::end is past the closing quote of a quoted name
    size_t tail_end = tail_begin;
    std::vector<Tok> rest;
    Tok t;
    while (lx.peek(t) && t.line == open.line) {
        lx.next(t);
        rest.push_back(t);
        tail_end = t.end;
    }
    f.tail = std::string(trim_view(lx.text().substr(tail_begin, tail_end - tail_begin)));

    // Validate the shape of the tail.
    auto is_num = [](const Tok& k) {
        double d;
        return !k.quoted && parse_double(k.text, &d);
    };
    if (!rest.empty() && rest[0].is("[")) {
        f.valve = true;
        // [ ux uy uz uoff ] [ vx vy vz voff ] rot sx sy (+ optional extras)
        if (rest.size() < 15) lx.error(open.line, "truncated Valve 220 texture axes");
        static const int kShape[] = {-1, 1, 1, 1, 1, -2, -1, 1, 1, 1, 1, -2, 1, 1, 1};
        for (size_t i = 0; i < 15; ++i) {
            const int want = kShape[i];
            const bool ok = want == -1 ? rest[i].is("[") : want == -2 ? rest[i].is("]") : is_num(rest[i]);
            if (!ok) lx.error(open.line, "malformed Valve 220 texture axes");
        }
        for (size_t i = 15; i < rest.size(); ++i) {
            if (!is_num(rest[i])) lx.error(open.line, "unexpected text after the face's texture scale");
        }
    } else {
        if (rest.size() < 5) lx.error(open.line, "truncated face: expected offset, rotation and scale");
        for (const Tok& k : rest) {
            if (!is_num(k)) lx.error(open.line, "unexpected text after the face's texture name");
        }
    }
    return f;
}

MapBrush parse_brush(Lexer& lx, const Tok& open) {
    MapBrush b;
    b.line = open.line;
    Tok t;
    for (;;) {
        if (!lx.next(t)) lx.error(open.line, "unterminated brush");
        if (t.is("}")) break;
        if (t.is("(")) {
            b.faces.push_back(parse_face(lx, t));
            continue;
        }
        if (t.is("patchDef2") || t.is("patchDef3") || t.is("brushDef") || t.is("brushDef3")) {
            lx.error(t.line, format("unsupported map feature '%.*s' (brush primitives / patches)",
                                    static_cast<int>(t.text.size()), t.text.data()));
        }
        lx.error(t.line, format("unexpected '%.*s' in brush", static_cast<int>(t.text.size()), t.text.data()));
    }
    return b;
}

}  // namespace

DPlane MapFace::plane() const {
    const DVec3 n = normalize(cross(points[0] - points[1], points[2] - points[1]));
    return DPlane{n, dot(n, points[1])};
}

std::string MapEntity::get(std::string_view key, std::string_view fallback) const {
    for (const auto& entry : std::views::reverse(keys)) {
        if (entry.first == key) return entry.second;
    }
    return std::string(fallback);
}

bool MapEntity::has(std::string_view key) const {
    for (const auto& kv : keys) {
        if (kv.first == key) return true;
    }
    return false;
}

void MapEntity::set(std::string_view key, std::string_view value) {
    bool done = false;
    for (size_t i = 0; i < keys.size();) {
        if (keys[i].first == key) {
            if (!done) {
                keys[i].second = std::string(value);
                done = true;
                ++i;
            } else {
                keys.erase(keys.begin() + static_cast<std::ptrdiff_t>(i));
            }
        } else {
            ++i;
        }
    }
    if (!done) keys.emplace_back(std::string(key), std::string(value));
}

void MapEntity::remove(std::string_view key) {
    for (size_t i = 0; i < keys.size();) {
        if (keys[i].first == key) {
            keys.erase(keys.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

MapFile parse_map(std::string_view text, const std::string& source_name) {
    MapFile map;
    map.source_name = source_name;
    Lexer lx(text, source_name);
    Tok t;
    bool any_valve = false;
    while (lx.next(t)) {
        if (!t.is("{")) {
            lx.error(t.line, format("expected '{' to start an entity, got '%.*s'", static_cast<int>(t.text.size()),
                                    t.text.data()));
        }
        MapEntity e;
        e.line = t.line;
        for (;;) {
            Tok k;
            if (!lx.next(k)) lx.error(e.line, "unterminated entity");
            if (k.is("}")) break;
            if (k.is("{")) {
                MapBrush b = parse_brush(lx, k);
                for (const MapFace& f : b.faces) any_valve = any_valve || f.valve;
                e.brushes.push_back(std::move(b));
                continue;
            }
            if (!k.quoted) {
                lx.error(k.line,
                         format("expected a quoted key, got '%.*s'", static_cast<int>(k.text.size()), k.text.data()));
            }
            Tok v;
            if (!lx.next(v) || !v.quoted) lx.error(k.line, "key without a quoted value");
            e.keys.emplace_back(std::string(k.text), std::string(v.text));
        }
        map.entities.push_back(std::move(e));
    }
    if (map.entities.empty()) fail("%s: no entities", source_name.c_str());
    if (map.entities[0].classname() != "worldspawn") {
        fail("%s:%d: the first entity must be worldspawn", source_name.c_str(), map.entities[0].line);
    }
    const bool valve_key = map.entities[0].get("mapversion") == "220";
    map.format = (any_valve || valve_key) ? MapFormat::Valve220 : MapFormat::Quake;
    return map;
}

MapFile load_map(const fs::path& path) {
    const std::string text = read_text_file(path);
    return parse_map(text, path.string());
}

std::string write_map(const MapFile& map, std::string_view comment) {
    std::string out;
    out.reserve(64 * 1024);
    out += "// Game: Spellstrike\n";
    out += map.format == MapFormat::Valve220 ? "// Format: Valve\n" : "// Format: Quake\n";
    if (!comment.empty()) {
        out += "// ";
        out += comment;
        out += "\n";
    }
    for (size_t ei = 0; ei < map.entities.size(); ++ei) {
        const MapEntity& e = map.entities[ei];
        out += "// entity " + std::to_string(ei) + "\n{\n";
        for (const auto& kv : e.keys) out += "\"" + kv.first + "\" \"" + kv.second + "\"\n";
        for (size_t bi = 0; bi < e.brushes.size(); ++bi) {
            out += "// brush " + std::to_string(bi) + "\n{\n";
            for (const MapFace& f : e.brushes[bi].faces) {
                for (const std::string& point : f.point_text) out += "( " + point + " ) ";
                out += f.texture;
                if (!f.tail.empty()) out += " " + f.tail;
                out += "\n";
            }
            out += "}\n";
        }
        out += "}\n";
    }
    return out;
}

}  // namespace grimc
