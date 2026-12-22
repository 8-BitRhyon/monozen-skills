// Run: node dotfiles/hex/hex.config.test.mjs [path/to/hex.config.ts]   (Node 22.13 or newer)
import { readFileSync } from "node:fs";
import { stripTypeScriptTypes } from "node:module";

const file = process.argv[2] ?? new URL("./hex.config.ts", import.meta.url);
const source = readFileSync(file, "utf8").replace(/^import .*@hex\/commands.*$/m, "const defineHexConfig = (c) => c;");
const hex = await import("data:text/javascript;base64," + Buffer.from(stripTypeScriptTypes(source)).toString("base64"));

const unchanged = [
  "Do you know why it failed?",
  "Let me know if you know the answer.",
  "What kind of updates do we need?",
  "I like this kind of thing.",
  "That's not what I mean, though.",
  "It is clean and like the old one.",
  "Put it on the left, or rather the right.",
  "Do comprehensive research.",
  "Do it.",
  "Will do.",
  "Have it ready by noon.",
  "Which is fine.",
  "May is a good month.",
  "What I want to do next is fix the menu.",
  "When I restart, the panel disappears.",
  "If you want, the panel can stay.",
  "Build, test, and deploy it.",
  "That's how it is, right?",
  "Open the browser. Then close the tab.",
  "Find out why it was left over.",
  "Make it faster. Get rid of the rest.",
  "Docker is great.",
  "I use it for a period of time.",
  "The colon is a punctuation mark.",
  "Add a new line of code.",
  "Fix number 2 first.",
  "Press the right arrow key.",
  "It costs twenty five dollars.",
  "Do that just because it looks good.",
  "It's mostly due to the fact that it is old.",
  "Tomorrow morning I will restart it.",
  "Currently running apps use memory.",
  "However you want to do it.",
  "Check the storage, e.g. the drive.",
  "Use version 3.9.1 and open example.com today.",
];

const prose = [
  ["Can you check the storage", "Can you check the storage?"],
  ["Can you check the storage.", "Can you check the storage?"],
  ["Um, I think, uh, we need this.", "I think, we need this."],
  ["It's, you know, fine.", "It's fine."],
  ["Turn on the the lock.", "Turn on the lock."],
  ["We need the red one, scratch that, the blue one.", "We need the blue one."],
  ["I need the, fact sheet.", "I need the fact sheet."],
  ["I skipped it because it was slow.", "I skipped it, because it was slow."],
  ["By the way the panel is gone.", "By the way, the panel is gone."],
  ["Also the font is off.", "Also, the font is off."],
  ["Right now it is fine.", "Right now, it is fine."],
  ["It costs five dollars.", "It costs $5."],
  ["Raise it to 80 percent.", "Raise it to 80%."],
  ["My email is user at gmail dot com.", "My email is user@gmail.com."],
  ["First line new line second line.", "First line\nSecond line."],
  ["Buy these. Bullet point milk. Bullet point eggs.", "Buy these.\n- Milk.\n- Eggs."],
  ["Hello comma world period", "Hello, world."],
  ["I am done with it", "I am done with it."],
];

const code = [
  ["camel case user profile service", "userProfileService"],
  ["screaming snake case max retry count", "MAX_RETRY_COUNT"],
  ["const total plus equals five", "const total += 5"],
  ["git commit -m fix the bug.", "git commit -m fix the bug"],
  ["Do it now.", "Do it now."],
  ["What kind of error is this?", "What kind of error is this?"],
  ["Write an arrow function for this.", "Write an arrow function for this."],
];

const cases = [
  ...unchanged.map((text) => [hex.deterministicProsePolish, text, text]),
  ...prose.map(([input, want]) => [hex.deterministicProsePolish, input, want]),
  ...code.map(([input, want]) => [hex.deterministicCodePolish, input, want]),
];

let failed = 0;
for (const [polish, input, want] of cases) {
  const got = polish(input);
  if (got === want) continue;
  failed++;
  console.log(`FAIL ${JSON.stringify(input)}\n  got  ${JSON.stringify(got)}\n  want ${JSON.stringify(want)}`);
}
console.log(`${cases.length - failed} of ${cases.length} passed`);
process.exit(failed ? 1 : 0);
