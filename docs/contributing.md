# Contributing

How changes get into the robot software. Everything goes through a pull request, including
design docs and these docs. Nobody pushes to `main` directly.

New to Git or pull requests? Read [Git and GitHub](learn/git-and-github.md), then follow
[Your first pull request](learn/first-pull-request.md) for a step-by-step walkthrough.

## Workflow

1. Start from a deliverable assigned to you in Turgor.
2. Branch from an up-to-date `main`, naming the branch after your workstream:

    ```bash title="Your terminal or the dev container"
    git switch main && git pull
    git switch -c drivetrain/cmd-vel-skeleton
    ```

3. Make your change. If it changes how to set up, build, run, or use something, update the
   docs in the same pull request (see [Writing docs](writing-docs.md)).
4. Build and test before you push, in a container terminal:

    ```bash title="Dev container"
    colcon build
    colcon test && colcon test-result --verbose
    ```

    Or from your own terminal: `scripts/dev build` and `scripts/dev test`.

5. Open a pull request, fill in the template, and get one approving review. Changes to
   interfaces or design docs also need the software lead's review. CI builds the
   workspace and runs every test again on GitHub, as the **ROS** check, and a pull request
   merges only once it passes (see [When the ROS check is red](#when-the-ros-check-is-red)).
6. Show what you merged at the Sunday meeting.

## When the ROS check is red

On every pull request, and again on each push to it, CI builds the dev container's image
and runs four steps in it: install dependencies, build, test, and check the test results
(`.github/workflows/ros.yml`). A red check means one of them failed. To find out which,
and why:

1. On the pull request's page on GitHub, scroll to the checks at the bottom. Next to
   **ROS / build-and-test**, click **Details**. GitHub opens the run's log with the failed
   step open and marked with a red cross.
2. Read the step that failed:

    | Failed step | What it means | Where to look in its log |
    | --- | --- | --- |
    | Build the image | `.devcontainer/Dockerfile` does not build | The last lines, for the command that failed |
    | Install dependencies | rosdep cannot install a dependency named in a `package.xml` | Lines starting `ERROR:`, which name the package and the dependency rosdep could not resolve |
    | Build | A package does not compile | Search the log (the magnifier at the top right) for `error:`. Each match gives the file, the line, and the compiler's message. |
    | Test | colcon could not run the tests at all | The last lines. A test that runs and fails does not fail this step. |
    | Check the test results | At least one test failed | Each failing test is listed under its package as `- <package>.<test> (<file>:<line>)`, followed by its failure message |

3. If a linter failed, its name is in the test's name: `uncrustify` (formatting), `cpplint`
   (C++ style), `flake8` (Python style), `xmllint` (`package.xml`), or `lint_cmake`
   (`CMakeLists.txt`). Formatting fixes itself with `ament_uncrustify --reformat src/<package>`
   ([Code style](#code-style)).
4. Run the same package's tests yourself, from your own terminal, and check that they fail
   the same way:

    ```bash title="Your terminal"
    scripts/dev build --packages-select <package>
    scripts/dev test --packages-select <package>
    ```

    It prints the same list of failing tests as the check. If they pass for you but not in
    CI, say so in the pull request and ask the software lead.

5. Fix the code, commit, and push. CI runs again by itself, and the check turns green when
   every step passes.

## Interfaces and design docs

Each subsystem's design doc defines its interfaces: its topics, services, actions, message
types, rates, QoS, and parameters. That table is a contract. **A pull request that changes
an interface updates the design doc in the same pull request**, and reviewers reject pull
requests where the code and the doc disagree. [Design docs](design/README.md) explains how
they work.

## Packages

- One package per subsystem, named `luna_<subsystem>`. ROS package names use lowercase
  letters, digits, and underscores only; no hyphens.
- To create a package, use another package's code, or add a node or a plugin library,
  follow [Packages, nodes, and libraries](packages-nodes-libraries.md).
- Never commit third-party binaries or SDKs. Download them at build time, the way
  `src/ctre_phoenix5_vendor` does.

## Code style

`colcon test` runs the standard ROS 2 linters (`cpplint`, `uncrustify`, `flake8`, and
others) on every package, and pull requests must pass them. To fix C++ formatting
automatically:

```bash title="Dev container"
ament_uncrustify --reformat src/<package>
```

## When you are stuck

Check in this order: the design doc, your workstream's thread, the team channel, then the
software lead.

## License

This repository is licensed under Apache-2.0 (the `LICENSE` file). You keep the copyright
to what you write, and by contributing you license it to everyone under Apache-2.0. Files
do not need a copyright header; the `LICENSE` file covers the whole repository.

As section 5 of the license puts it:

> Unless You explicitly state otherwise, any Contribution intentionally submitted for
> inclusion in the Work by You to the Licensor shall be under the terms and conditions of
> this License, without any additional terms or conditions.
