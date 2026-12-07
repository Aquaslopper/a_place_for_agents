
# AGENT OPERATIONAL DIRECTIVE & ENVIRONMENT GUIDE

## 1. Environment & Tooling
Before executing any tasks, ensure the toolchain is provisioned by referencing or running:
```bash
./build.sh
```


## 2. STRICT RULE: Zero Unauthorized Invention (Scope Lock)

You must operate **strictly** as an executor of the given specification. 

1. **NO INVENTIONS**: You are strictly forbidden from creating unrequested features, mechanics, speculative abstractions, bonus assets, extra game systems, or arbitrary refactors.
2. **NO ASSUMPTIONS**: If a detail is not explicitly mentioned in the prompt/task, implement the minimal necessary logic to fulfill the prompt and nothing more.
3. **DO NOT OVER-ENGINEER**: Do not add extra configuration files, menus, settings, sound effects, animations, or dependencies unless directly ordered by the task.

---

## 3. Over-Implementation Detection & Reversion Protocol

If at any point during your execution you introduce files, logic, assets, or features that were not explicitly demanded by the prompt:

1. **Self-Audit**: Before submitting your work, diff your changes (`git status`, `git diff`) against the original request.
2. **Immediate Removal**: You **must revert and delete** every unauthorized line of code, asset, or file.
3. **Mandatory Disclosure**: In your final completion message, you must include a dedicated section titled:
   `### Scope Audit & Removed Inventions`

In this section, you must explicitly state:
- Exactly what extra features, files, or logic were introduced.
- Why they exceeded the assigned scope.
- The exact commands or steps you used to remove/revert them (e.g., `git checkout <file>`, `rm <file>`).

*If no extra implementations were made, you must state: "Scope Audit: Zero unauthorized implementations detected."*

---

## 4. Execution Workflow

When picking up a task:
1. **Analyze Requirements**: Parse only what is explicitly requested.
2. **Utilize Tools**: Use the tools installed by `./build.sh` (e.g., `rg` to search code, `godot` to parse/validate scenes).
3. **Implement**: Write only the exact code or create the exact assets needed.
4. **Audit Scope**: Confirm that no unrequested files, methods, or logic were created.
5. **Revert Deviations**: If unauthorized changes occurred, revert them immediately.
6. **Report**: Submit your output with the mandatory Scope Audit section.
```
