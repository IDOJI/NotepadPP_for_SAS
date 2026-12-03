# Notepad++ for SAS

**[Download NotepadSASPortable.exe for Windows x64 (v2.96)](https://github.com/IDOJI/NotepadPP_for_SAS/releases/latest/download/NotepadSASPortable.exe)**

Run the EXE and open a `.sas` file, or choose **SAS > Open Example** to try the editor. The portable includes Notepad++, SAS syntax highlighting, and a searchable outline. Select a section to jump to its code or drag it to reorder it.

[Usage guide](USAGE.md) · [Version history](release/versions.json)

## macOS

SAS Editor runs on Intel and Apple silicon Macs with macOS 13 or later. [Download the macOS app](https://github.com/IDOJI/NotepadPP_for_SAS/releases/latest/download/SASEditor-macOS.zip)

## Build from source

- **Windows plugin** — Run `.\build.ps1` in PowerShell to build and test. Close Notepad++ and run `.\install.ps1` to install the plugin.
- **macOS app** — Run `./build-macos.sh` with Apple Command Line Tools installed.

[Third-party notices](THIRD_PARTY_NOTICES.md)

## Publish a signed Windows release

1. Set up an Azure Artifact Signing **Public Trust** certificate profile with a verified publisher identity. Assign the **Artifact Signing Certificate Profile Signer** role to a Microsoft Entra application at the certificate profile scope.
2. Create the GitHub Actions environment `windows-code-signing` and restrict deployments to release tags matching `portable-build-v*`. Configure the Entra application's GitHub OIDC federated credential for that environment. For this repository the subject is `repo:IDOJI/NotepadPP_for_SAS:environment:windows-code-signing`.
3. In the GitHub environment, set the configuration variables `AZURE_CLIENT_ID`, `AZURE_TENANT_ID`, `AZURE_SUBSCRIPTION_ID`, `ARTIFACT_SIGNING_ENDPOINT` (the HTTPS endpoint for the account's Azure region), `ARTIFACT_SIGNING_ACCOUNT`, and `ARTIFACT_SIGNING_PROFILE`. The workflow authenticates through OIDC.
4. Update `release/versions.json` and the download version above, then tag the release commit `portable-build-v<major>.<minor>`. The workflow signs both EXEs, checks their Authenticode signatures and timestamps, and runs the launcher checks before publishing. Existing downloads require a new signed release to show the verified publisher.

Share the signed GitHub Releases download with users. The Windows preview workflow produces an unsigned test build. SmartScreen can still warn about a newly signed EXE while Microsoft establishes its reputation. [Microsoft's SmartScreen guidance](https://learn.microsoft.com/windows/apps/package-and-deploy/smartscreen-reputation)

[Azure Artifact Signing quickstart](https://learn.microsoft.com/azure/artifact-signing/quickstart) · [GitHub OIDC setup](https://github.com/Azure/artifact-signing-action/blob/v1/docs/OIDC.md)
