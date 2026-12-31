// The rules for dropping a metric in ui/panel.html, by the same table that telemetry_tests.cpp uses for Layout.cpp.
//   bun test tests/panel-rules.test.js
import { expect, test } from "bun:test";
import { readFileSync } from "node:fs";
import { join } from "node:path";

const read = path => readFileSync(join(import.meta.dir, "..", path), "utf8");
const marked = read("ui/panel.html").match(/\/\/ ---- Metric rules ----.*\n([\s\S]*?)\/\/ ---- End of metric rules ----/);
if (!marked) throw new Error("ui/panel.html has no marked metric rules");
const { dropMetric } = new Function(marked[1] + "return { dropMetric };")();
const table = JSON.parse(read("testdata/metric_drops.json"));

const RESULTS = ["Done", "WentToBack", "Promoted", "AlreadyHere", "Full", "Clash", "NeedsForeground", "TooManyPanels", "TooManyStacks", "LastMetric", "Invalid"];
const plain = stacks => stacks.map(({ id, panels }) => ({ id, panels }));
// The app always sends them; the table leaves them out where there are none
const withStrips = stacks => stacks.map(s => ({ ...s, panels: s.panels.map(p => p.widget ? p : { above: [], below: [], ...p }) }));
const panelCount = ({ panels }) => panels.filter(p => !p.widget).length;

for (const { name, before, mates, drop, result, after } of table) {
    test(name, () => {
        const state = { stacks: withStrips(before), mates, other: "kept" };
        const copy = structuredClone(state);
        const now = dropMetric(state, { graph: drop.graph, who: drop.who }, drop.from, drop.at, drop.panel);
        expect(now.result).toBe(result);
        expect(plain(now.state.stacks)).toEqual(withStrips(after));
        expect(state).toEqual(copy);
        if (RESULTS.indexOf(result) > 2) {
            expect(now.state).toBe(state);
        } else {
            expect(now.state.other).toBe("kept");
            const canAddStack = after.filter(panelCount).length < 4;  // only stacks with panels count
            expect(now.state.stacks.map(s => s.canAdd)).toEqual(after.map(s => panelCount(s) ? panelCount(s) < 5 : canAddStack));
            expect(now.state.canAddStack).toBe(canAddStack);
        }
    });
}

test("the table has every result", () => {
    expect([...new Set(table.map(c => c.result))].sort()).toEqual([...RESULTS].sort());
});
