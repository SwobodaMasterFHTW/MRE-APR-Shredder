#version: 0.02
#Author: Tom Doberenz

#current version
"""
    -opens map
    -shows robot pose and orientation in center
    -imports /scan message from parser
    -starts scan-parser.cpp on startup
    -displays obstacles in reach of LiDAR
"""


#using other cpp files
import subprocess
from pathlib import Path


import math #need math for robotics
import tkinter as tk    #gui library


import ctypes as ct     #needed to process cpp data structure and also keeps the same structure
import mmap             #needed for shared memory implementation to python
import time         
import posix_ipc        #process the POSIX- objects /scan & /scan_sem from the cpp parser

# Visible map width in metres = size / scale.
size = 500  #window size
scale = 50  #pixels per metre
max_measure = 360

#pthon class that defines the data coming from shared memory
#class must match the data format of the scan parser 
class ScanData(ct.Structure):
    #alignment must match the cpp ScanData struct coming from the parser
    _fields_ = [
        ("seq", ct.c_uint32),
        ("angle_min", ct.c_double),
        ("angle_max", ct.c_double),
        ("angle_increment", ct.c_double),
        ("range_min", ct.c_double),
        ("range_max", ct.c_double),
        ("ranges", ct.c_double*max_measure),
        ("intensities", ct.c_double*max_measure),
        ("count", ct.c_int),
        ("frame_id", ct.c_char*32),
    ]

#this class processes the opening/closing and reading of the semaphore socket
class ScanReader:
    def __init__(self, memory_name="/scan", semaphore_name="/scan_sem"):
        
        #opens the semaphore
        self.semaphore = posix_ipc.Semaphore(semaphore_name)
        self.memory = None
        shared = None
        try:
            #opens /scan to read - the gui should not manipulate the parser
            shared = posix_ipc.SharedMemory(memory_name, read_only=True)
            if shared.size != ct.sizeof(ScanData):  #checking if the shared size matches the expected size - if not -> closing
                raise ValueError(f"ScanData size mismatch: C++ {shared.size} | Python {ct.sizeof(ScanData)}")
            self.memory = mmap.mmap(shared.fd, ct.sizeof(ScanData), access=mmap.ACCESS_READ)
        except Exception:
            self.close()
            raise
        finally:
            if shared is not None:
                shared.close_fd()
    #copies the /Scan independently if the parser is processing, the gui can proceed to work
    def read(self):
        try:
            self.semaphore.acquire(timeout=0)
        except posix_ipc.BusyError:
            return None

        try:
            snapshot = ScanData.from_buffer_copy(self.memory[:ct.sizeof(ScanData)])
        finally:
            self.semaphore.release()

        if not 0 <= snapshot.count <= max_measure:
            raise ValueError("Invalid scan count: check the C++ ScanData layout")
        return snapshot

    #closes the handles of the reader 
    def close(self):
        if self.memory is not None:
            self.memory.close()
            self.memory = None
        if self.semaphore is not None:
            self.semaphore.close()
            self.semaphore = None


#processes the /scan data to coordinates
#x,y,theta are the robot positions in Meters
def scan_points(scan, x, y, theta):
    if scan is None or scan.count == 0:
        return
    if not 0 < scan.count <= max_measure:
        raise ValueError("Invalid scan count")
    if not all(math.isfinite(v) for v in (
        scan.angle_min, scan.angle_increment, scan.range_min, scan.range_max
    )):
        raise ValueError("Invalid scan metadata")
    if not 0 <= scan.range_min < scan.range_max or (
        scan.count > 1 and scan.angle_increment == 0
    ):
        raise ValueError("Invalid range limits or angular increment")

    for i in range(scan.count):
        distance = scan.ranges[i]
        if not math.isfinite(distance) or not scan.range_min <= distance <= scan.range_max:
            continue
        angle = theta + scan.angle_min + i * scan.angle_increment
        yield x + distance * math.cos(angle), y + distance * math.sin(angle)

#placeholder for the /odom parser data later
def read_pose():
    # Dummy x, y, heading in radians. Put your pose reader here later.
    return 0.0, 0.0, 0.0

#draws map, center robot position 
def draw_map(canvas, x, y, yaw, scan=None):
    #cleaning the map on start up
    canvas.delete("all")
    center = size / 2
    half_span = center / scale


    #vertical lines
    for world_x in range(math.ceil(x-half_span), math.floor(x+half_span)+1):
        px = center + (world_x-x) * scale
        color = "#aaaaaa" if world_x == 0 else "#e5e5e5"
        canvas.create_line(px, 0, px, size, fill=color)
        canvas.create_text(px, size-10, text=str(world_x), fill="#666666")
    #horizontal lines
    for world_y in range(math.ceil(y-half_span), math.floor(y+half_span)+1):
        py = center - (world_y-y) * scale
        color = "#aaaaaa" if world_y == 0 else "#e5e5e5"
        canvas.create_line(0, py, size, py, fill=color)
        canvas.create_text(12, py, text=str(world_y), fill="#666666")

    #draws the obstacles as red circles
    for obstacle_x, obstacle_y in scan_points(scan, x, y, yaw):
        px = center + (obstacle_x-x) * scale
        py = center - (obstacle_y-y) * scale
        if 0 <= px < size and 0 <= py < size:
            canvas.create_oval(px-3, py-3, px+3, py+3, fill="#d33b32", outline="")
    
    
    
    
    #obstacles are created here
    canvas.create_oval(center-8, center-8, center+8, center+8, fill="#1677cc", outline="")
    canvas.create_line(
        center, center, center+30*math.cos(yaw), center-30*math.sin(yaw),
        fill="#0000cc", width=3, arrow=tk.LAST
    )


def main():
    window = tk.Tk()
    window.title("map")
    window.resizable(False, False)

    pose_text = tk.StringVar()
    status = tk.StringVar()
    tk.Label(window, textvariable=pose_text, font=("Arial", 13)).pack(pady=10)
    canvas = tk.Canvas(window, width=size, height=size, bg="white", highlightthickness=0)
    canvas.pack(padx=10)
    tk.Label(window, text="X right | Y up | Grid: 1m").pack(pady=8)
    tk.Label(window, textvariable=status).pack(pady=(0, 8))
    reader = latest = last_seq = last_received = None

    # These callbacks belong inside main(), so they can access its variables.
    def update():
        nonlocal reader, latest, last_seq, last_received
        try:
            if reader is None:
                reader = ScanReader()
            snapshot = reader.read()
            if snapshot is not None and snapshot.count == 0:
                latest = last_seq = last_received = None
            elif snapshot is not None and snapshot.seq != last_seq:
                list(scan_points(snapshot, 0.0, 0.0, 0.0))
                latest, last_seq, last_received = snapshot, snapshot.seq, time.monotonic()

            if latest is None:
                status.set("Waiting for laser samples from parser")
            else:
                age = time.monotonic() - last_received
                frame = latest.frame_id.decode("utf-8", errors="replace")
                status.set(
                    f"Scan {latest.seq}: {latest.count} readings | {frame}"
                    if age < 1.0 else f"No new scan for {age:.1f} s - showing last returns"
                )
        except posix_ipc.ExistentialError:
            status.set("Waiting for /scan and /scan_sem - start the C++ scan parser")
        except (ValueError, OSError, posix_ipc.Error) as error:
            status.set(str(error))
            latest = None


        #reads the current pose -- currently all zero because dummy function returns 0
        x, y, yaw = read_pose()
        pose_text.set(
            f"X: {x:.2f} m Y: {y:.2f} m Orientation: {math.degrees(yaw):.1f} deg"
        )
        draw_map(canvas, x, y, yaw, latest)
        window.after(100, update)

    def close():
        if reader is not None:
            reader.close()
        window.destroy()

    window.protocol("closing window", close)
    update()
    window.mainloop()


if __name__ == "__main__":
    executable = Path(__file__).resolve().with_name("scan-parser")
    parser_process = subprocess.Popen([str(executable)])
    
    try:
        main()
    finally:
        parser_process.terminate()
        parser_process.wait()