/* Graphics Output Protocol (provided by the uefi firmware... its just a normal framebuffer) */
#include <drivers/graphics/gop.h>
#include <paging/PageFrameAllocator.h>
#include <memory.h>
#include <cstr.h>
#include <math.h>
#include <kerrno.h>
#include <memory/heap.h>
#include <paging/PageTableManager.h>
#include <drivers/filesystems/devfs/devfs.h>
#include <drivers/serial/serial.h>

long mmap_fb_gop(void *context, uint64_t vaddr, size_t size, size_t offset, uint64_t vm_flags) {
    drivers::GOP *gop = (drivers::GOP*)context;

    task_t* self = task_scheduler::get_current_task();
    
    __m_area_t *vma = self->vmm->find_vma(vaddr);
    if (!vma) return -EINVAL;

    vma->flags |= VM_MMIO;

    uint64_t fb_phys = virtual_to_physical((uint64_t)gop->framebuffer) + offset;

    uint64_t pt_flags = (1ULL << PT_Flag::User) | (1ULL << PT_Flag::Present) | (1ULL << PT_Flag::Write) | (1ULL << PT_Flag::CacheDisable) | (1ULL << PT_Flag::WriteThrough);
    
    for (uint64_t i = 0; i < size; i += PAGE_SIZE) {
        self->vmm->_page_table_manager->MapMemory(
            (void*)(vaddr + i), 
            (void*)(fb_phys + offset + i), 
            pt_flags
        );
    }

    return 0;
}


int fb_gop_ioctl(void *context, uint64_t op, char* argp){
    uint32_t request = op & 0xFFFFFFFF;

    task_t *self = task_scheduler::get_current_task();

    drivers::GOP *gop = (drivers::GOP*)context;

    serialf2("req: %x\n", request);
    
    if (request == FBIOGET_FSCREENINFO) {
        fb_fix_screeninfo fix;
        memset(&fix, 0, sizeof(fix));
        
        strncpy(fix.id, "dioOS FB", 15);
        fix.smem_start = virtual_to_physical((uint64_t)gop->framebuffer); // The physical address of the framebuffer
        fix.smem_len = gop->pitch * gop->height;
        fix.type = 0;   // FB_TYPE_PACKED_PIXELS
        fix.visual = 2; // FB_VISUAL_TRUECOLOR
        fix.line_length = gop->pitch;
        
        self->write_to_userspace(argp, &fix, sizeof(fix));
        return 0;
    }

    if (request == FBIOGET_VSCREENINFO) {
        fb_var_screeninfo var;
        memset(&var, 0, sizeof(var));
        
        var.xres = gop->width;
        var.yres = gop->height;
        var.xres_virtual = gop->width;
        var.yres_virtual = gop->height;
        var.bits_per_pixel = gop->bits_per_pixel;
        
        var.red.offset = 16;    var.red.length = 8;
        var.green.offset = 8;   var.green.length = 8;
        var.blue.offset = 0;    var.blue.length = 8;
        var.transp.offset = 24; var.transp.length = 8;
        
        self->write_to_userspace(argp, &var, sizeof(var));
        return 0; // Success!
    }

    if (request == FBIOPUT_VSCREENINFO) {
        // The user application is trying to set the resolution. 
        // We can't dynamically change GOP resolution, 
        // so we just pretend we successfully applied it!
        // What could possibly go wrong? Have it render only on
        // part of the screen?
        return 0;
    }

    return -EINVAL;
}

devfs_ops_t gop_ops = {
    .ioctl = fb_gop_ioctl,
    .mmap = mmap_fb_gop,
};

namespace drivers{
    int fb_id = 0;

    GOP::GOP(limine_framebuffer* fb){
        // Set the width
        this->width = fb->width;

        // Set the height
        this->height = fb->height;

        // Set the pitch
        this->pitch = fb->pitch;

        // Set the Bit Depth
        this->bits_per_pixel = fb->bpp;

        // Set the framebuffer address
        this->framebuffer = (uint32_t*)fb->address;

        // Allocate the backbuffer
        size_t total_size = this->pitch * this->height;

        globalPTM.MapMemory(this->framebuffer, (void*)virtual_to_physical((uint64_t)this->framebuffer), (1UL << Write) | (1UL << WriteThrough));

        this->backbuffer = (uint32_t*)malloc(total_size);
        memset(this->backbuffer, 0, total_size);
        memset(this->framebuffer, 0, total_size);

        char buffer[24];
        stringf(buffer, sizeof(buffer), "/fb%d", fb_id);

        devfs::mknod(buffer, S_IFCHR | 0666, &gop_ops, this);

        vnode_t *node = devfs::resolve_path(buffer);

        vnode_attributes_t attrs;
        attrs.valid = VNODE_ATTR_RDEV;
        attrs.rdev = (29 << 8) | 0;

        node->set_attributes(&attrs);
        node->close();

        fb_id = __atomic_fetch_add(&fb_id, 1, __ATOMIC_SEQ_CST);
    }

    void GOP::PlotPixel(uint16_t x, uint16_t y, uint32_t color){
        /* Limit x / y */
        x = min(x, width - 1);
        y = min(y, height - 1);

        /* Calculate the address */
        uint32_t bytes_per_pixel = this->bits_per_pixel / 8;
        size_t byte_offset = y * this->pitch + x * bytes_per_pixel;
        uint32_t* pixel = (uint32_t*)((uint8_t*)framebuffer + byte_offset);
        uint32_t* bpixel = (uint32_t*)((uint8_t*)backbuffer + byte_offset);

        /* Set the pixel */
        *bpixel = color;
    }

    uint32_t GOP::GetPixel(uint16_t x, uint16_t y){
        /* Limit x / y */
        x = min(x, width - 1);
        y = min(y, height - 1);

        /* Calculate the address */
        uint32_t bytes_per_pixel = this->bits_per_pixel / 8;
        size_t byte_offset = y * this->pitch + x * bytes_per_pixel;
        uint32_t* pixel = (uint32_t*)((uint8_t*)backbuffer + byte_offset);

        /* Read the value */
        return *pixel;
    }
    void GOP::DrawRectangle(uint16_t x_start, uint16_t y_start, uint16_t w, uint16_t h, uint32_t color){
        /* If start outside screen, nothing to do */
        if (x_start >= this->width || y_start >= this->height) return;

        /* Clip width/height */
        uint32_t rect_w = (uint32_t)w;
        uint32_t rect_h = (uint32_t)h;
        if (rect_w == 0 || rect_h == 0) return;
        if (rect_w > this->width - x_start) rect_w = this->width - x_start;
        if (rect_h > this->height - y_start) rect_h = this->height - y_start;

        uint32_t bytes_per_pixel = this->bits_per_pixel / 8;

        uint32_t y_end = y_start + rect_h;
        for (uint32_t y = y_start; y < y_end; y++){
            size_t row_offset = y * this->pitch + x_start * bytes_per_pixel;
            uint32_t* start_px = (uint32_t*)((uint8_t*)framebuffer + row_offset);
            uint32_t* bf_start_px = (uint32_t*)((uint8_t*)backbuffer + row_offset);

            for (uint32_t x = 0; x < rect_w; x++){
                //start_px[x] = color;
                bf_start_px[x] = color;
            }
        }
    }

    void GOP::ClearScreen(uint32_t color){
        /* Calculate the length in pixels */
        uint32_t bytes_per_pixel = this->bits_per_pixel / 8;
        uint32_t pitch_pixels = this->pitch / bytes_per_pixel;
        size_t total_pixels = pitch_pixels * this->height;

        uint32_t* fb = this->framebuffer;
        uint32_t* bb = this->backbuffer;

        for (size_t i = 0; i < total_pixels; i++){
            //fb[i] = color;
            bb[i] = color;
        }
    }

    void GOP::Scroll(int y_pixels){
        // Cast to uint8_t* to perform byte-accurate math
        uint8_t* byte_buffer = (uint8_t*)backbuffer;
        
        // Calculate offsets in bytes
        size_t row_bytes = pitch;
        size_t total_height_bytes = height * pitch;
        size_t scroll_bytes = y_pixels * pitch;
        size_t remaining_bytes = total_height_bytes - scroll_bytes;

        // Move the memory up
        memmove(byte_buffer, byte_buffer + scroll_bytes, remaining_bytes);

        // Clear the bottom area
        memset(byte_buffer + remaining_bytes, 0, scroll_bytes);
    }

    void GOP::Update(){
        size_t total_size = this->height * this->pitch;
        memcpy(this->framebuffer, this->backbuffer, total_size);
    }

    void GOP::Update(int x, int y, int w, int h){
        // Lets not copy outside our vram space
        if (x < 0) { w += x; x = 0; }
        if (y < 0) { h += y; y = 0; }
        if (x + w > width) w = width - x;
        if (y + h > height) h = height - y;
        
        if (w <= 0 || h <= 0) return;

        // Calculate Offsets
        uint32_t bpp_bytes = this->bits_per_pixel / 8;
        size_t copy_width_bytes = w * bpp_bytes;
        size_t start_offset = (y * this->pitch) + (x * bpp_bytes);

        // Get byte-pointers to the start of the dirty region
        uint8_t* dest_ptr = (uint8_t*)this->framebuffer + start_offset;
        uint8_t* src_ptr  = (uint8_t*)this->backbuffer + start_offset;

        // If the width of our update matches the screen pitch, the memory is mathematically contiguous. We can do one massive copy.
        if (copy_width_bytes == this->pitch) {
            memcpy(dest_ptr, src_ptr, h * this->pitch);
        } 
        else {
            // We are updating a box in the middle of the screen. We must skip the bytes between the right side
            // of the box and the left side of the next row.
            for (int i = 0; i < h; i++) {
                memcpy(dest_ptr, src_ptr, copy_width_bytes);
                dest_ptr += this->pitch;
                src_ptr += this->pitch;
            }
        }
    }
}