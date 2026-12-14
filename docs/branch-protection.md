# Main branch protection

The repository's GitHub integration does not expose branch ruleset administration. A repository administrator can apply this configuration in **Settings → Rules → Rulesets → New branch ruleset**.

## Ruleset settings

- Name: `Protect main`
- Enforcement status: **Active**
- Target branches: include the branch `main`
- Bypass list: **none** for routine contributors; retain only an explicitly approved administrator emergency path if repository policy requires one
- Require a pull request before merging
  - Required approvals: **1**
  - Dismiss stale approvals when new commits are pushed
  - Require approval of the most recent reviewable push, if available
- Require status checks to pass before merging
  - Require branches to be up to date before merging
  - Add these stable job check names after they appear in the check picker:
    - `CI Gate`
    - `Sanitizers / Linux`
    - `CodeQL / C++`
- Block force pushes
- Restrict deletions

Do not require every platform matrix leg as a separate ruleset entry. `CI Gate` is the version-independent aggregate that fails unless the full Core CI matrix succeeds. The security job names are explicit workflow job names and do not contain runner-image versions.

## Apply and verify

1. Save the ruleset with enforcement set to **Active**.
2. Confirm the ruleset targets `main` and that no ordinary team or app bypass remains.
3. Open a small test pull request and verify the three required checks appear with the exact names above.
4. Confirm GitHub blocks merge while a required check is pending or failing, and blocks a direct push to `main` for a non-bypass actor.
5. Record the ruleset URL, verification date, and any required administrative bypass in issue [#75](https://github.com/SamDevlab/Openbrowser/issues/75).

GitHub may display checks as `<workflow> / <job>` in some repository views. Select the entries whose job portions exactly match the names above; do not select versioned runner labels such as `ubuntu-latest` as required contexts.
