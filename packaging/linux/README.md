# Linux preview CI

[Depot CI](https://depot.dev/docs/ci/quickstart) builds the LSM client and makes
a downloadable preview for x86-64 Linux. To enable it, the repository owner
connects `janoschbl/LSM` to the **Depot Code Access** app. Depot CI supports
personal GitHub repos. Its separately managed GitHub Actions runners require a
GitHub organization.

Once the workflow is on the default branch, Depot starts it on relevant
pushes and pull requests. You can also run **LSM Linux preview** from the Depot
dashboard or test a working tree before merging:

```sh
depot ci run --workflow .depot/workflows/linux-preview.yml --repo janoschbl/LSM
```

The build job compiles one binary in Debian 12 and statically links SDL3. The
matrix downloads one candidate by artifact ID, checks its SHA-256, installs
the documented client dependencies, and runs the CLI from a path with spaces.
The checks do not start a VM, need KVM, or exercise a graphics driver. Reims
and macOS media are supplied separately on the user's machine.

Only share a candidate for which all four smoke jobs passed. Before calling a
distro supported, run `lsm doctor`, complete setup, open and type in a Mac app
window, and restart the VM on a physical desktop with a compatible kernel and
GPU. The workflow does not publish GitHub Releases.
