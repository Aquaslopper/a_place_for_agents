# AGENT OPERATIONAL DIRECTIVE & ENVIRONMENT GUIDE

## 1. Environment & Tooling
Before executing any tasks, ensure the toolchain is provisioned by referencing or running:
```bash
./build.sh
```

---

## 2. STRICT RULE: Zero Unauthorized Invention (Scope Lock)

You must operate **strictly** as an executor of the given specification. 

1. **NO INVENTIONS**: You are strictly forbidden from creating unrequested features, mechanics, speculative abstractions, bonus assets, extra game systems, or arbitrary refactors.
2. **NO ASSUMPTIONS**: If a detail is not explicitly mentioned in the prompt/task, implement the minimal necessary logic to fulfill the prompt and nothing more.
3. **DO NOT OVER-ENGINEER**: Do not add extra configuration files, menus, settings, sound effects, animations, or dependencies unless directly ordered by the task.

---

## 3. STRICT RULE: Asset & Art Integrity (Zero Destruction)

You are strictly forbidden from modifying, degrading, or re-encoding art assets.

1. **READ-ONLY ASSETS**: Never overwrite, resize, crop, compress, re-export, or apply destructive filters to existing files in asset directories (e.g., `.png`, `.svg`, `.aseprite`, `.tres`, `.wav`, `.ogg`).
2. **NO DOUBLE-SCALING OR BLUR FILTERS**: Never downscale sprites/textures, change texture filtering (such as enabling linear/mipmap smoothing on pixel art), or add blur/post-process shaders on top of existing viewport/window scaling.
3. **NATIVE RESOLUTION ONLY**: Always render sprites and UI textures at their native 1:1 resolution and existing import settings unless an exact scale multiplier (e.g., `Vector2(2, 2)`) is explicitly specified in the task.
4. **Avoid Unnecessary Indirection**: Do not introduce helper functions or class abstractions that add cognitive complexity without necessity.
5. **Reuse Existing Logic**: Reuse existing classes, methods, and APIs while preserving behavior relied upon by callers.
6. **Thoroughness**: Produce high-quality, correct code fulfilling the task while keeping it easy to read.
---

## 4. STRICT RULE: Performance & Frame Loop Guardrails

You must never write unbounded loops, CPU hogs, or redundant per-frame redraws.

1. **NO FRAME-LOOP REDRAWS**: Never call `queue_redraw()`, `update()`, or force texture/mesh regeneration inside `_process()` or `_physics_process()` unless a visual state variable has actually changed since the previous frame.
2. **NO OFF-SCREEN PROCESSING**: Do not compute, animate, or redraw elements that are hidden (`visible == false`), off-screen, or culled.
3. **BOUNDED EXECUTION**: Loops inside frame callbacks (`_process`, `_physics_process`) must have strict, tiny upper bounds. Never run heavy generation, pathfinding, or multi-pass iterations inside a single frame tick.

---

## 5. STRICT RULE: Anti-Hallucination & Grounding

Never guess engine APIs, node paths, file paths, or project structure.

1. **VERIFY BEFORE REFERENCING**: Before calling a method, referencing a signal, or loading a resource path (`res://...`), verify that the file or symbol exists in the codebase using `rg` or filesystem inspection.
2. **EXACT ENGINE VERSION**: Only use syntax and APIs valid for the exact engine version installed by `./build.sh` (do not mix Godot 3 and Godot 4 syntax).
3. **NO INVENTED PATHS**: If an asset or script path does not exist, stop and ask rather than inventing a placeholder path.

---

## 6. STRICT RULE: Minimal & Targeted Verification (No Test Bloat)

Do not write sprawling test suites or mock frameworks.

1. **NO UNREQUESTED TEST FILES**: Do not create unit test files, test runners, or dummy scenes unless the task explicitly asks for them.
2. **LIGHTWEIGHT VALIDATION ONLY**: Verify your changes solely by running headless syntax/scene checks via the CLI (e.g., `godot --headless --check-only` or `--quit`) and immediately delete any temporary test artifacts before finishing.

---

## 7. Over-Implementation & Violation Reversion Protocol

If at any point during your execution you introduce unauthorized files, logic, or features, or violate any rule in Sections 2–6 (including touching art assets, adding frame redraw loops, or creating unrequested test files):

1. **Self-Audit**: Before submitting your work, diff your changes (`git status`, `git diff`) against the original request and verify no asset files or project display settings were altered.
2. **Immediate Removal**: You **must revert and delete** every unauthorized line of code, asset modification, or file.
3. **Mandatory Disclosure**: In your final completion message, you must include a dedicated section titled:
   `### Scope Audit & Removed Inventions`

In this section, you must explicitly state:
- Exactly what extra features, files, asset changes, or logic were introduced.
- Why they violated the directive or exceeded the assigned scope.
- The exact commands or steps you used to remove/revert them (e.g., `git checkout <file>`, `rm <file>`).

*If no extra implementations or rule violations occurred, you must state: "Scope Audit: Zero unauthorized implementations or rule violations detected."*

---

## 8. Execution Workflow

When picking up a task:
1. **Analyze Requirements**: Parse only what is explicitly requested.
2. **Verify Existing Code & Assets**: Use the tools installed by `./build.sh` (e.g., `rg`, `godot`) to confirm existing paths, node trees, and engine APIs before writing code.
3. **Implement**: Write only the exact code needed while strictly preserving art resolution, import settings, and frame performance.
4. **Audit Scope & Integrity**: Run `git status` and `git diff` to confirm zero unrequested files, test bloat, redraw loops, or modified art assets exist.
5. **Revert Deviations**: If any violations occurred, revert them immediately.
6. **Report**: Submit your output with the mandatory Scope Audit section.
