# Publication policy

Openbrowser publishes releases through the tagged workflow described in the
[release process](release-process.md). A release must use the tested artifact
and its verified checksum. Do not publish a package when a required gate or
manual qualification remains unresolved.

## Review before publication

- Confirm the tag, version, commit and release notes refer to the same build.
- Check the active branch rules and the required CI results for that commit.
- Preserve applicable licenses, notices, source attribution and dependency
  provenance in source and packaged distributions.
- Review the contents for credentials, private browsing data and unpublished
  research. Keep private material out of public issues, artifacts and notes.
- Describe experimental features and language coverage according to the
  qualified build. Do not present unmerged work as released.

Report security concerns through the [security policy](../SECURITY.md).
Check the [active main ruleset](https://github.com/SamDevlab/Openbrowser/rules/29528658)
before publication.
