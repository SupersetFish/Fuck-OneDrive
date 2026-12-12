# Recovery behavior and test coverage

## v0.2.0

- The UI keeps inspection, recovery and Windows changes separate. Copying keeps sources by default. Only an explicit confirmation in the recovery dialog can request deletion.
- The scanner chooses a known folder already inside an identified OneDrive root or an existing matching mirror. An unrelated custom path is never a fallback recovery source.
- The system repair step checks the live shell path against the scan before changing a redirected folder. It skips unrelated locations and local reparse-point destinations.
- Existing files are never passed to an overwrite operation. The copy job uses SHA-256 to compare content, keeps different local versions and records results for each file.
- Before optional deletion, the app opens the source and destination with sharing restricted to reads, rechecks both hashes and requests deletion through the verified source handle. Aliases of the same file are rejected.
- Cloud placeholders may require a network connection and a running OneDrive client. The scan does not make cloud-only content available.
- The app does not upload logs. The GitHub link opens the repository in the default browser on request.

## Automated checks

CTest creates a unique temporary directory in its build tree. Only the test process changes its own local data environment variable. Cases cover Unicode paths, directory boundaries, custom and redirected folders, file changes after scanning, a known SHA-256 vector, first copy, identical files, name conflicts, hard links, cancellation, missing files, deletion refusal and confirmed cleanup. Tests inspect the recovery log and manifest.

The screenshot commands use a separate read-only dataset. They do not test the live Windows shell.

## Limits

This suite does not stop an actual sync client, modify live folder registrations, restart Explorer, simulate a managed tenant or verify every OneDrive Files On-Demand state. Test those operations in a disposable profile before broad deployment. Changes are scoped to the current account. There is no automatic rollback of Windows settings or copies already written. Filesystem and sync state can change during a job. Review the manifest, retain an independent backup and rescan after changes.
