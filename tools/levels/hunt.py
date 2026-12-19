#!/usr/bin/env python3
"""Find push routes and explore small changes to gem-level sketches. See README.md."""

import argparse
from collections import deque
from itertools import chain
from pathlib import Path
from random import Random


class Board:
    def __init__(self, rows):
        self.rows = rows
        self.width = len(rows[0]) if rows else 0
        if not self.width or any(len(row) != self.width for row in rows):
            raise ValueError("Expected a rectangular map")
        if any(c != "#" for c in rows[0] + rows[-1]) or any(
                row[0] != "#" or row[-1] != "#" for row in rows):
            raise ValueError("Enclose the map in # walls")
        cells = "".join(rows)
        if set(cells) - set("#.@RGBYrgby01234567*$!%"):
            raise ValueError("Unknown map character")
        self.pickups = frozenset(i for i, c in enumerate(cells) if c in "*$!%")
        if cells.count("@") != 1 or not self.pickups:
            raise ValueError("Expected one player and at least one pickup")
        self.start = cells.index("@")
        self.dirs = {1: "d", -1: "a", self.width: "s", -self.width: "w"}
        self.floor = {i for i, c in enumerate(cells) if c != "#"}
        self.crates, self.goals, self.gates = [], [], []
        for n, color in enumerate("RGBY"):
            raised, lowered = str(n), str(n + 4)
            if not set(cells).intersection((color, color.lower(), raised, lowered)):
                continue
            if cells.count(color) != 1 or cells.count(color.lower()) != 1:
                raise ValueError(f"Expected one crate and shadow for {color}")
            self.crates.append(cells.index(color))
            self.goals.append(cells.index(color.lower()))
            self.gates.append(({i for i, c in enumerate(cells) if c == raised},
                               {i for i, c in enumerate(cells) if c == lowered}))
        self.viable = [self.reverse_pushes(goal) for goal in self.goals]

    def reverse_pushes(self, goal):
        # Even with every gate open, can the crate get back to its shadow?
        cells = {goal}
        queue = deque([goal])
        while queue:
            p = queue.popleft()
            for d in self.dirs:
                if p+d in self.floor and p+2*d in self.floor and p+d not in cells:
                    queue.append(p+d)
                    cells.add(p+d)
        return cells

    def open_cells(self, boxes):
        free = self.floor.difference(boxes)
        for pos, goal, gates in zip(boxes, self.goals, self.gates):
            free.difference_update(gates[pos == goal])
        return free

    def reachable(self, start, free):
        visited = {start}
        queue = deque([start])
        while queue:
            p = queue.popleft()
            for d in self.dirs:
                if p+d in free and p+d not in visited:
                    visited.add(p+d)
                    queue.append(p+d)
        return visited

    def solve(self, budget):
        # Search one push at a time. Every reachable gem can be collected
        # on foot before pushing, since collecting only removes obstacles.
        todo = deque([(self.start, tuple(self.crates), self.pickups, None)])
        seen = set()
        for _ in range(budget):
            if not todo:
                break
            player, boxes, remaining, parent = todo.popleft()
            free = self.open_cells(boxes)
            # If a gate wants to close under the player, walking away
            # would lose the option of pushing directly from that gate.
            if player not in free:
                for d in self.dirs:
                    if player+d in free:
                        todo.appendleft((player+d, boxes, remaining, (parent, self.dirs[d])))
                region = {player}
            else:
                region = self.reachable(player, free)
            found = remaining.intersection(region)
            remaining = remaining - found
            key = (boxes, min(region), remaining)
            if key in seen:
                continue
            seen.add(key)
            if not remaining:
                return self.route((parent, (player, boxes, found, None)))
            for i, box in enumerate(boxes):
                for d in self.dirs:
                    dest = box+d
                    if box-d not in region or dest not in free or dest not in self.viable[i]:
                        continue
                    moved = boxes[:i] + (dest,) + boxes[i+1:]
                    step = (player, boxes, found, (box-d, d))
                    todo.append((box, moved, remaining, (parent, step)))
        return None

    def walk(self, start, targets, free):
        queue = deque([(start, "")])
        visited = {start}
        while queue:
            pos, path = queue.popleft()
            if pos in targets:
                return pos, path
            for d, key in self.dirs.items():
                if pos+d in free and pos+d not in visited:
                    queue.append((pos+d, path + key))
                    visited.add(pos+d)
        raise RuntimeError("Unable to reconstruct walk")

    def route(self, link):
        steps = []
        while link:
            link, step = link
            steps.append(step)
        path = ""
        for step in reversed(steps):
            if isinstance(step, str):
                path += step
                continue
            player, boxes, found, push = step
            free = self.open_cells(boxes)
            while found:
                player, walk = self.walk(player, found, free)
                path += walk
                found = found - {player}
            if push:
                stand, direction = push
                _, walk = self.walk(player, {stand}, free)
                path += walk + self.dirs[direction].upper()
        return path


def variants(board, rng, count):
    # Keep the outline, vaults, pickups and gate wiring intact.
    cells = "".join(board.rows)
    shifts = [(i, i+d) for i, c in enumerate(cells) if c in "RGBYrgby"
              for d in board.dirs if cells[i+d] == "."]
    rng.shuffle(shifts)
    for i, j in shifts[:count]:
        changed = list(cells)
        changed[i], changed[j] = changed[j], changed[i]
        w = board.width
        yield Board(["".join(changed[p:p+w]) for p in range(0, len(cells), w)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("map", type=Path)
    parser.add_argument("--trials", type=int, default=0, help="sample nearby layouts")
    parser.add_argument("--seed", type=int, default=0)
    parser.add_argument("--budget", type=int, default=200000, help="states per layout")
    parser.add_argument("--route", action="store_true", help="print the solution")
    args = parser.parse_args()
    if args.trials < 0 or args.budget < 1:
        parser.error("Use a nonnegative trial count and positive budget")
    try:
        board = Board(args.map.read_text().splitlines())
    except (OSError, ValueError) as error:
        parser.error(str(error))
    best = -1
    for candidate in chain([board], variants(board, Random(args.seed), args.trials)):
        route = candidate.solve(args.budget)
        if route:
            pushes = sum(c.isupper() for c in route)
            if pushes > best:
                best = pushes
                print("\n".join(candidate.rows))
                print(f"{pushes} pushes, {len(route)} moves", flush=True)
                if args.route:
                    print(route)
    if best < 0:
        raise SystemExit("No route found within the search limits")


if __name__ == "__main__":
    main()
