/* The importer without its window: node import.mjs <H4EK tags folder> <mod folder> [set,set...] [nochief] */
import fs from "node:fs"; import path from "node:path"; import vm from "node:vm";
const html = fs.readFileSync(new URL("./Echo Ops Armor Importer.html", import.meta.url), "utf8"), code = /<script id="core">([\s\S]*?)<\/script>/.exec(html)[1];
const EchoArmor = vm.runInThisContext(code + "\nEchoArmor"), [tags, mod, sets, chief] = process.argv.slice(2);
const r = await EchoArmor.run({read: async p => { try { return new Uint8Array(fs.readFileSync(path.join(tags, p))); } catch { return null; } },
	write: async (p, b) => { const f = path.join(mod, p); fs.mkdirSync(path.dirname(f), {recursive: true}); fs.writeFileSync(f, b); }, only: sets && sets !== "all" ? sets.split(",") : null, chief: chief !== "nochief"});
console.log(JSON.stringify(r));
