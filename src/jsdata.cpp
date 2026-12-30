#include "jsdata.h"

#include <QHash>
#include <QStringDecoder>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {

struct Node;
using Ref = std::shared_ptr<Node>;

struct Node {
    enum Kind { Scalar, Object, Array } kind = Scalar;
    QVariant scalar;
    std::vector<std::pair<QString, Ref>> members;
    std::vector<Ref> items;
};

struct SyntaxError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Parser {
public:
    Parser(const QByteArray &src, qsizetype pos) : s(src), p(pos) {}

    Ref value(int depth = 0)
    {
        if (depth > 100)
            throw SyntaxError("nested too deeply");
        const char c = peek();
        if (c == '"' || c == '\'')
            return scalar(string());
        if (c == '{')
            return object(depth);
        if (c == '[')
            return array(depth);
        if (c == '(')
            return parenthesised(depth);
        if (c == '-' || c == '.' || isdigit(uchar(c)))
            return scalar(number());
        return word(depth);
    }

private:
    const QByteArray &s;
    qsizetype p;
    QHash<QString, Ref> vars;

    static Ref scalar(const QVariant &v)
    {
        auto n = std::make_shared<Node>();
        n->scalar = v;
        return n;
    }

    char peek()
    {
        while (p < s.size() && isspace(uchar(s[p])))
            ++p;
        if (p >= s.size())
            throw SyntaxError("unexpected end");
        return s[p];
    }
    bool accept(char c)
    {
        if (peek() != c)
            return false;
        ++p;
        return true;
    }
    void expect(char c)
    {
        if (!accept(c))
            throw SyntaxError("unexpected character");
    }

    QString identifier()
    {
        peek();
        const qsizetype start = p;
        while (p < s.size() && (isalnum(uchar(s[p])) || s[p] == '_' || s[p] == '$'))
            ++p;
        if (p == start)
            throw SyntaxError("identifier expected");
        return QString::fromLatin1(s.mid(start, p - start));
    }

    QString string()
    {
        const char quote = peek();
        ++p;
        QString out;
        qsizetype run = p;
        const auto flush = [&] { out += QString::fromUtf8(s.constData() + run, p - run); };
        while (p < s.size() && s[p] != quote) {
            if (s[p] != '\\') {
                ++p;
                continue;
            }
            flush();
            if (++p >= s.size())
                break;
            const char e = s[p++];
            const auto hex = [&](int len) {
                bool ok = false;
                const ushort u = s.mid(p, len).toUShort(&ok, 16);
                if (!ok)
                    throw SyntaxError("bad escape");
                p += len;
                out += QChar(u);
            };
            switch (e) {
            case 'n': out += u'\n'; break;
            case 'r': out += u'\r'; break;
            case 't': out += u'\t'; break;
            case 'b': out += u'\b'; break;
            case 'f': out += u'\f'; break;
            case 'v': out += u'\v'; break;
            case '0': out += QChar(0); break;
            case 'x': hex(2); break;
            case 'u': hex(4); break;
            default: out += QLatin1Char(e);
            }
            run = p;
        }
        if (p >= s.size())
            throw SyntaxError("unterminated string");
        flush();
        ++p;
        return out;
    }

    double number()
    {
        const qsizetype start = p;
        while (p < s.size() && (isdigit(uchar(s[p])) || strchr("+-.eE", s[p])))
            ++p;
        bool ok = false;
        QByteArray t = s.mid(start, p - start);
        t.replace("-.", "-0.");
        const double d = t.startsWith('.') ? ('0' + t).toDouble(&ok) : t.toDouble(&ok);
        if (!ok)
            throw SyntaxError("bad number");
        return d;
    }

    Ref object(int depth)
    {
        auto n = std::make_shared<Node>();
        n->kind = Node::Object;
        expect('{');
        while (!accept('}')) {
            const char c = peek();
            const QString key = c == '"' || c == '\'' ? string() : identifier();
            expect(':');
            n->members.emplace_back(key, value(depth + 1));
            if (!accept(',') && peek() != '}')
                throw SyntaxError("bad object");
        }
        return n;
    }

    Ref array(int depth)
    {
        auto n = std::make_shared<Node>();
        n->kind = Node::Array;
        expect('[');
        while (!accept(']')) {
            if (accept(',')) { // hole
                n->items.push_back(scalar({}));
                continue;
            }
            n->items.push_back(value(depth + 1));
            if (!accept(',') && peek() != ']')
                throw SyntaxError("bad array");
        }
        return n;
    }

    Ref word(int depth)
    {
        const QString w = identifier();
        if (w == u"true" || w == u"false")
            return scalar(w == u"true");
        if (w == u"null" || w == u"undefined" || w == u"NaN" || w == u"Infinity")
            return scalar({});
        if (w == u"void") {
            value(depth + 1);
            return scalar({});
        }
        if (w == u"new") { // new Date(ms), new Set([...]): keep the argument
            identifier();
            const auto args = arguments(depth);
            return args.empty() ? scalar({}) : args.front();
        }
        if (w == u"Array") {
            arguments(depth);
            auto n = std::make_shared<Node>();
            n->kind = Node::Array;
            return n;
        }
        if (const auto it = vars.constFind(w); it != vars.cend())
            return *it;
        if (accept('.')) { // __sveltekit_x.defer(3): the value is streamed later in the page
            identifier();
            arguments(depth);
            return scalar({});
        }
        throw SyntaxError("unknown name");
    }

    std::vector<Ref> arguments(int depth)
    {
        std::vector<Ref> out;
        expect('(');
        while (!accept(')')) {
            out.push_back(value(depth + 1));
            if (!accept(',') && peek() != ')')
                throw SyntaxError("bad arguments");
        }
        return out;
    }

    // Leaves p after the bracket matching the one at p.
    void skipBlock()
    {
        int level = 0;
        do {
            const char c = peek();
            if (c == '"' || c == '\'') {
                string();
                continue;
            }
            level += (c == '{') - (c == '}');
            ++p;
        } while (level > 0);
    }

    // (function(a,b){a.x=1;b[0]=2;return {...}}(arg1,arg2)): how shared values are written.
    Ref parenthesised(int depth)
    {
        expect('(');
        peek();
        if (!s.mid(p, 8).startsWith("function")) {
            const Ref v = value(depth + 1);
            expect(')');
            return v;
        }
        p += 8;
        std::vector<QString> names;
        expect('(');
        while (!accept(')')) {
            names.push_back(identifier());
            accept(',');
        }
        peek();
        const qsizetype body = p;
        skipBlock();
        const auto args = arguments(depth);
        expect(')');
        const qsizetype end = p;

        const auto outer = vars;
        for (size_t i = 0; i < names.size(); ++i)
            vars[names[i]] = i < args.size() ? args[i] : scalar({});
        p = body + 1;
        const Ref result = statements(depth);
        vars = outer;
        p = end;
        return result;
    }

    Ref statements(int depth)
    {
        for (;;) {
            const QString w = identifier();
            if (w == u"return")
                return value(depth + 1);
            const Ref target = vars.value(w);
            if (!target)
                throw SyntaxError("unknown name");
            if (accept('.')) {
                const QString key = identifier();
                expect('=');
                target->kind = Node::Object;
                target->members.emplace_back(key, value(depth + 1));
            } else {
                expect('[');
                const bool named = peek() == '"';
                const QString key = named ? string() : QString();
                const int index = named ? 0 : int(number());
                expect(']');
                expect('=');
                const Ref v = value(depth + 1);
                if (named) {
                    target->kind = Node::Object;
                    target->members.emplace_back(key, v);
                } else {
                    if (index < 0 || index > 100000)
                        throw SyntaxError("bad index");
                    target->kind = Node::Array;
                    while (int(target->items.size()) <= index)
                        target->items.push_back(scalar({}));
                    target->items[size_t(index)] = v;
                }
            }
            expect(';');
        }
    }
};

QVariant toVariant(const Ref &n, int &left, int depth = 0)
{
    if (--left < 0) // values that contain each other can multiply without end
        throw SyntaxError("too much data");
    if (depth > 60) // only a cycle gets this deep
        return {};
    if (n->kind == Node::Object) {
        QVariantMap m;
        for (const auto &[k, v] : n->members)
            m.insert(k, toVariant(v, left, depth + 1));
        return m;
    }
    if (n->kind == Node::Array) {
        QVariantList l;
        for (const auto &v : n->items)
            l.append(toVariant(v, left, depth + 1));
        return l;
    }
    return n->scalar;
}

void appendValue(QVariantList &out, const QByteArray &html, qsizetype start)
{
    try {
        int left = 500000;
        out.append(toVariant(Parser(html, start).value(), left));
    } catch (const SyntaxError &e) {
        qWarning("skipped page data at %lld: %s", qlonglong(start), e.what());
    }
}

} // namespace

QVariantList JsData::pageData(const QByteArray &html)
{
    static const QByteArray marker = "type:\"data\",data:", wrapped = "return {";
    QVariantList out;
    for (qsizetype at = 0; (at = html.indexOf(marker, at)) >= 0; at += marker.size()) {
        // Repeated values: (function(a){return {type:"data",data:{...}}}(true))
        if (at >= wrapped.size() && QByteArrayView(html).sliced(at - wrapped.size(), wrapped.size()) == wrapped) {
            QVariantList whole;
            appendValue(whole, html, html.lastIndexOf("(function(", at));
            for (const QVariant &v : std::as_const(whole))
                out.append(v.toMap().value(QStringLiteral("data")));
        } else {
            appendValue(out, html, at + marker.size());
        }
    }
    return out;
}

QVariantList JsData::streamed(const QByteArray &html)
{
    static const QByteArray marker = ".resolve(", then = "() => ";
    QVariantList values, out;
    for (qsizetype at = 0; (at = html.indexOf(marker, at)) >= 0;) {
        at += marker.size();
        if (const qsizetype start = html.indexOf(then, at); start >= 0 && start - at <= 12)
            appendValue(values, html, start + then.size());
    }
    for (const QVariant &v : std::as_const(values))
        out.append(v.toList().value(0));
    return out;
}
