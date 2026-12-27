import sphwin as tk

count = 0

root = tk.Tk()
root.title("SpheraOS Tkinter!")
root.config(bg="lightgray")

lbl = tk.Label(root, text="Hello from REAL Python Tk!", fg="blue", bg="lightgray")
lbl.pack(pady=4)

cnt_lbl = tk.Label(root, text="Clicks: 0", fg="black", bg="lightgray")
cnt_lbl.pack(pady=2)

cv = tk.Canvas(root, width=296, height=70, bg="white")
cv.pack(pady=3)
cv.create_rectangle(10, 10, 90, 60, fill="cyan", outline="blue")
cv.create_rectangle(110, 20, 190, 60, fill="yellow", outline="brown")
cv.create_line(10, 60, 286, 10, fill="red")
cv.create_text(200, 30, text="320x200", fill="green")

def on_click():
    global count
    count += 1
    cnt_lbl.config(text="Clicks: " + str(count))

btn_frame = tk.Frame(root, bg="lightgray", width=300, height=28)
btn_frame.pack(pady=2)

tk.Button(btn_frame, text="Click me", command=on_click, bg="white", fg="black").place(x=8, y=2)
tk.Button(btn_frame, text="Quit", command=root.quit, bg="lightred", fg="black").place(x=112, y=2)

root.mainloop()
