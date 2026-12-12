"""Derive a private launch profile without changing the user's SpiceCFG file."""
import os
import sys
import xml.etree.ElementTree as ET


def configure(tree, online, profile):
    games = [item for item in tree.iter("game") if item.get("name") == profile]
    if not profile or len(games) != 1:
        raise SystemExit("Expected a single matching profile in SpiceCFG.")
    game = games[0]
    for option in game.iter("option"):
        name = option.get("name")
        # Do not load optional DLLs from a shared or previously used profile.
        # Apply this only to the temporary copy passed to the launcher.
        if name == "k":
            option.set("value", "")
        elif not online and name in {"url", "p", "card0", "card1", "sp2x-autocard"}:
            option.set("value", "")
        elif online and name in {"ea", "smartea"}:
            option.set("value", "")


if __name__ == "__main__":
    tree = ET.parse(sys.argv[1])
    configure(tree, os.getenv("MWT_ONLINE") == "1", os.environ["MWT_PROFILE"])
    tree.write(sys.argv[2], encoding="utf-8", xml_declaration=True)
