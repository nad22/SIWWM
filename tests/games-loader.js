// Loads a QML JavaScript library of the Games module, with its imports, into Node.
const fs = require("node:fs");
const path = require("node:path");

const views = path.join(__dirname, "..", "modules", "games", "views");

exports.load = function load(file) {
    const imports = {};
    const source = fs.readFileSync(path.join(views, file), "utf8")
        .replace(/^\.pragma library\r?$/m, "")
        .replace(/^\.import "(.+)" as (\w+)\r?$/gm, (_, name, alias) => {
            imports[alias] = load(name);
            return "";
        });
    const names = [...source.matchAll(/^(?:var|function) (\w+)/gm)].map(match => match[1]);
    // A function instead of a vm context, whose slow globals would dominate the run time.
    return new Function(...Object.keys(imports), `${source}\nreturn { ${names.join(", ")} };`)(...Object.values(imports));
};
