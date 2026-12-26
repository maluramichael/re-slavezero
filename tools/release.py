"""Release: puts the tag v<version of CMakeLists.txt> on the pushed master and pushes it.

    uv run --no-project python -I tools/release.py --dry-run     only checks
    uv run --no-project python -I tools/release.py

.github/workflows/build.yml builds from exactly that commit and makes the GitHub release with tools/release-notes.md.
Refuses a dirty work tree, a commit that is not origin/master, a tag that exists, notes that do not name the version
and a commit whose build on GitHub is not green.
"""
import json
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent


def run(*args: str) -> str:
    done = subprocess.run(args, cwd=REPO, capture_output=True, text=True)
    if done.returncode:
        raise SystemExit(f"{' '.join(args)}: {done.stderr.strip()}")
    return done.stdout.strip()


def main() -> None:
    found = re.search(r"project\((\S+) VERSION ([0-9.]+)", (REPO / "CMakeLists.txt").read_text(encoding="utf-8"))
    if not found:
        raise SystemExit("no version in CMakeLists.txt")
    version, tag = found[2], f"v{found[2]}"
    if run("git", "status", "--porcelain", "--untracked-files=no"):
        raise SystemExit("work tree not clean: commit first")
    run("git", "fetch", "-q", "--tags", "origin")
    head = run("git", "rev-parse", "HEAD")
    if head != run("git", "rev-parse", "origin/master"):
        raise SystemExit("HEAD is not origin/master: push or pull first")
    if run("git", "tag", "-l", tag):
        raise SystemExit(f"tag {tag} exists: raise the version in CMakeLists.txt")
    if version not in (REPO / "tools/release-notes.md").read_text(encoding="utf-8"):
        raise SystemExit(f"tools/release-notes.md does not name {version}")
    github = next((u for u in run("git", "remote", "get-url", "--all", "--push", "origin").splitlines() if "github.com" in u), "")
    slug = re.sub(r"^.*github\.com[:/]|\.git$", "", github)
    if not slug:
        raise SystemExit("origin does not push to GitHub")
    runs = json.loads(run("gh", "run", "list", "-R", slug, "-c", head, "--workflow", "build.yml", "--json", "conclusion"))
    if not any(r["conclusion"] == "success" for r in runs):
        raise SystemExit(f"no green build of {head[:7]} on GitHub yet")
    if "--dry-run" in sys.argv[1:]:
        print(f"would tag {head[:7]} as {tag} and push it")
        return
    run("git", "tag", "-a", tag, "-m", f"{found[1]} {version}")
    run("git", "push", "origin", tag)
    print(f"pushed {tag}; GitHub builds and releases it: gh run list -R {slug} --workflow build.yml --limit 1")


if __name__ == "__main__":
    main()
