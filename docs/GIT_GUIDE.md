# Git and GitHub, explained for this project

You don't need to be a programmer to manage this project. Here's what the words mean and what you'll actually do.

## The big picture

```
 your computer                 GitHub (the website)                 GitHub's build computers
 ─────────────                 ────────────────────                 ────────────────────────
 project folder   ── push ──►  repository (the online   ── runs ──► builds Windows / Mac / Linux
 (a "clone")      ◄── pull ──  copy + full history)                 plugins, puts them under "Actions"
```

| Word | What it means here |
|---|---|
| **Repository (repo)** | The project folder *plus its entire history*. Yours lives on GitHub; any computer can have a copy. |
| **Commit** | A saved snapshot of the project with a short note ("Add whammy bar"). You can always go back to any commit, so nothing is ever really lost. |
| **Push** | Upload your new commits to GitHub. |
| **Pull** | Download commits from GitHub that you don't have yet (e.g. ones Claude made). |
| **Clone** | Download a full copy of a repo to your computer, the first time. |
| **Branch** | A parallel line of work. `main` is the official version; a branch lets you try something without breaking `main`. |
| **Pull request (PR)** | A proposal to merge a branch into `main`. GitHub shows exactly what changed, and you click **Merge** if you like it. |
| **GitHub Actions** | GitHub's free build robots. The file `.github/workflows/build.yml` tells them how to compile FretPainter every time something is pushed. |
| **Artifact** | A file the build robots produced, here the zipped plugins. |
| **Release** | A named, permanent download page (e.g. "v0.1.0") with the plugin zips attached. |

## Getting the plugin (no coding needed)

1. Go to your repository on github.com.
2. Click the **Actions** tab.
3. Click the most recent run with a green ✓.
4. Scroll to **Artifacts** and download `FretPainter-Windows`, `FretPainter-macOS` or `FretPainter-Linux`.
5. Follow [INSTALL.md](INSTALL.md).

A yellow dot means it's still building (about 5–15 minutes). A red ✗ means the build failed: tell Claude and paste the error, or just say "the build failed".

## Making your first official release

When you're happy with a version:
1. On GitHub, open the repo, click **Releases** (right side), then **Draft a new release**.
2. Under "Choose a tag" type `v0.1.0` and click **Create new tag**.
3. Click **Publish release**. The build robots attach the Windows, Mac and Linux zips automatically a few minutes later.

## Working on it yourself

The easiest way is **[GitHub Desktop](https://desktop.github.com)**, a free app with buttons instead of commands:
1. **File, then Clone repository**: pick FretPainter.
2. Change files with any editor.
3. GitHub Desktop lists what changed. Type a summary and click **Commit to main**.
4. Click **Push origin**. GitHub then builds new plugins automatically.
5. Click **Fetch / Pull origin** to get changes made elsewhere (for example, by Claude).

If you prefer the terminal, the same steps are:
```bash
git clone https://github.com/YOUR-NAME/FretPainter.git
```
```bash
git pull
```
```bash
git add -A
```
```bash
git commit -m "Describe what you changed"
```
```bash
git push
```

## Asking Claude for changes

Just describe what you want ("make the strings thicker", "add a whammy bar", "the bend on the high e sounds out of tune"). Claude will change the code, commit with a clear message, and push it. Usually that goes to a separate branch with a pull request, so you can look before merging. Then grab the new build from the Actions tab.

## Golden rules
* Commits are cheap and safe. Commit often with clear messages.
* Never be afraid of breaking something: any earlier commit can be restored.
* Don't commit the `build/` folder (it's huge and can always be regenerated; `.gitignore` already excludes it).
