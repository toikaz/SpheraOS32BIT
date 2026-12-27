"""
snake.py - Arcade Snake game for SpheraOS/32 using sphwin GUI.
Zero heavy stdlib imports (no random/math/logging/re).
Controls:
  Arrows / WASD  - Move
  Space / Enter  - Restart after Game Over
  P              - Pause / Resume
  Q / Esc        - Quit
"""

import time
import sphwin as sw

CELL = 10
COLS = 30      # 30 * 10 = 300 px wide
ROWS = 16      # 16 * 10 = 160 px tall
CW = COLS * CELL
CH = ROWS * CELL

_rng = int(time.time() * 1000) & 0x7FFFFFFF
if _rng == 0:
    _rng = 123456789


def rand_int(limit):
    global _rng
    _rng = (_rng * 1103515245 + 12345) & 0x7FFFFFFF
    return (_rng >> 8) % limit


root = sw.Tk()
root.title("Sphera Snake")
root.config(bg="darkgray")

hud = sw.Label(root, text="Score: 0   Best: 0   WASD/Arrows", fg="yellow", bg="darkgray")
hud.pack(pady=2)

cv = sw.Canvas(root, width=CW, height=CH, bg="black")
cv.pack(pady=2)

best = 0
snake = []
direction = (1, 0)
next_dir = (1, 0)
food = (10, 8)
score = 0
alive = True
paused = False
tick_id = 0


def spawn_food():
    used = set(snake)
    for _ in range(200):
        pos = (rand_int(COLS), rand_int(ROWS))
        if pos not in used:
            return pos
    for y in range(ROWS):
        for x in range(COLS):
            if (x, y) not in used:
                return (x, y)
    return (0, 0)


def reset_game():
    global snake, direction, next_dir, food, score, alive, paused, tick_id
    cx, cy = COLS // 2, ROWS // 2
    snake = [(cx, cy), (cx - 1, cy), (cx - 2, cy)]
    direction = (1, 0)
    next_dir = (1, 0)
    score = 0
    alive = True
    paused = False
    food = spawn_food()
    tick_id += 1
    update_hud()
    draw()
    root.after(140, lambda tid=tick_id: step(tid))


def update_hud():
    if not alive:
        hud.config(text="GAME OVER! Score: %d  Best: %d [R]" % (score, best))
    elif paused:
        hud.config(text="PAUSED  Score: %d  Best: %d [P]" % (score, best))
    else:
        hud.config(text="Score: %d   Best: %d   [P]ause [Q]uit" % (score, best))


def draw():
    cv.delete("all")
    # Subtle arena border
    cv.create_rectangle(0, 0, CW - 1, CH - 1, fill="", outline="gray")

    # Food (bright red apple with tiny highlight)
    fx, fy = food[0] * CELL, food[1] * CELL
    cv.create_rectangle(fx + 1, fy + 1, fx + CELL - 2, fy + CELL - 2, fill="red", outline="yellow")

    # Snake body + head
    for i, (sx, sy) in enumerate(snake):
        px, py = sx * CELL, sy * CELL
        if i == 0:
            cv.create_rectangle(px + 1, py + 1, px + CELL - 1, py + CELL - 1, fill="yellow", outline="white")
        else:
            col = "lightgreen" if (i % 2 == 1) else "green"
            cv.create_rectangle(px + 1, py + 1, px + CELL - 1, py + CELL - 1, fill=col, outline="black")

    if not alive:
        cv.create_rectangle(68, 56, 232, 102, fill="black", outline="red")
        cv.create_text(112, 66, text="GAME OVER", fill="lightred")
        cv.create_text(82, 84, text="Press Enter/Space", fill="white")
    elif paused:
        cv.create_rectangle(96, 64, 204, 96, fill="black", outline="cyan")
        cv.create_text(126, 76, text="PAUSED", fill="lightcyan")


def set_dir(dx, dy):
    global next_dir, _rng
    _rng = (_rng ^ (int(time.time() * 1000) & 0xFFFF) ^ ((dx + 2) * 31 + (dy + 2) * 17)) & 0x7FFFFFFF
    if not alive or paused:
        return
    # Prevent 180-degree reversal into self
    if (dx, dy) != (-direction[0], -direction[1]):
        next_dir = (dx, dy)


def toggle_pause(e=None):
    global paused
    if not alive:
        return
    paused = not paused
    update_hud()
    draw()


def on_restart(e=None):
    if not alive:
        reset_game()


def step(tid):
    global direction, food, score, best, alive
    if tid != tick_id:
        return
    if alive and not paused:
        direction = next_dir
        hx, hy = snake[0]
        nx, ny = hx + direction[0], hy + direction[1]

        # Hit wall or self
        if nx < 0 or nx >= COLS or ny < 0 or ny >= ROWS or (nx, ny) in snake:
            alive = False
            if score > best:
                best = score
            update_hud()
            draw()
            return

        snake.insert(0, (nx, ny))
        if (nx, ny) == food:
            score += 10
            if score > best:
                best = score
            food = spawn_food()
            update_hud()
        else:
            snake.pop()
        draw()

    # Gently speed up as score climbs (floor 65 ms)
    delay = max(65, 140 - (score // 20) * 8)
    root.after(delay, lambda t=tid: step(t))


# Controls: Arrow keys + WASD
root.bind("<Up>",     lambda e: set_dir(0, -1))
root.bind("<Down>",   lambda e: set_dir(0, 1))
root.bind("<Left>",   lambda e: set_dir(-1, 0))
root.bind("<Right>",  lambda e: set_dir(1, 0))
root.bind("w",        lambda e: set_dir(0, -1))
root.bind("s",        lambda e: set_dir(0, 1))
root.bind("a",        lambda e: set_dir(-1, 0))
root.bind("d",        lambda e: set_dir(1, 0))
root.bind("W",        lambda e: set_dir(0, -1))
root.bind("S",        lambda e: set_dir(0, 1))
root.bind("A",        lambda e: set_dir(-1, 0))
root.bind("D",        lambda e: set_dir(1, 0))
root.bind("p",        toggle_pause)
root.bind("P",        toggle_pause)
root.bind("r",        on_restart)
root.bind("R",        on_restart)
root.bind("<Return>", on_restart)
root.bind("<space>",  on_restart)
root.bind("q",        lambda e: root.quit())
root.bind("Q",        lambda e: root.quit())
root.bind("<Escape>", lambda e: root.quit())

reset_game()
root.mainloop()