"""Require the current remote master to be an ancestor of a PR's actual head."""
import argparse
import subprocess


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--head", required=True)
    parser.add_argument("--base", default="master")
    args = parser.parse_args()
    subprocess.run(["git", "fetch", "--no-tags", "origin", f"+refs/heads/{args.base}:refs/remotes/origin/{args.base}"], check=True)
    subprocess.run(["git", "merge-base", "--is-ancestor", f"origin/{args.base}", args.head], check=True)
    print("PR head contains current origin/" + args.base)


if __name__ == "__main__":
    main()
