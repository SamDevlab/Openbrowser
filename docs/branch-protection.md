# Main branch protection

An active repository ruleset named [Protect main](https://github.com/SamDevlab/Openbrowser/rules/29528658) now targets `main`. It was configured on 2026-12-14. The settings below record the live policy and provide steps to recreate or verify it.

## Ruleset settings

- Name: `Protect main`
- Enforcement status: **Active**
- Target branches: include the branch `main`
- Bypass list: **none**
- Require a pull request before merging
- Required approvals: **0** (the rule requires all changes to use a pull request; CI is the merge gate)
  - Dismiss stale approvals when new commits are pushed
- Require status checks to pass before merging
  - Require branches to be up to date before merging
  - Require these stable job check names:
    - `CI Gate`
    - `Sanitizers / Linux`
    - `CodeQL / C++`
- Block force pushes
- Restrict deletions
- Bypass actors: **none**

Do not require every platform matrix leg as a separate ruleset entry. `CI Gate` is the version-independent aggregate that fails unless the full Core CI matrix succeeds. The security job names are explicit workflow job names and do not contain runner-image versions.

## Apply and verify

1. Save the ruleset with enforcement set to **Active**.
2. Confirm the ruleset targets `main` and that no ordinary team or app bypass remains.
3. Confirm the three required checks appear with the exact names above on a pull request to `main`.
4. Confirm GitHub blocks merge while a required check is pending or failing, and blocks a direct push to `main` for all actors.
5. Record the ruleset URL and any future policy change in issue [#75](https://github.com/SamDevlab/Openbrowser/issues/75).

GitHub may display checks as `<workflow> / <job>` in some repository views. Select the entries whose job portions exactly match the names above; do not select versioned runner labels such as `ubuntu-latest` as required contexts.
