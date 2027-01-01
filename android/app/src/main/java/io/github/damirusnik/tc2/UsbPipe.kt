package io.github.damirusnik.tc2

import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbManager
import android.hardware.usb.UsbRequest
import java.io.IOException
import java.nio.ByteBuffer

/** Serial port of the firmware. Four reads wait at the system all the time, so a busy phone does not make the device lose samples. */
class UsbPipe(manager: UsbManager, device: UsbDevice) : Pipe() {
    private val conn = manager.openDevice(device) ?: throw IOException(tr("no access to the device", "kein Zugriff auf das Gerät", "нет доступа к прибору"))
    private val out: UsbEndpoint
    @Volatile private var closed = false

    init {
        val data = (0 until device.interfaceCount).map { device.getInterface(it) }.firstOrNull { it.interfaceClass == UsbConstants.USB_CLASS_CDC_DATA } ?: throw IOException(tr("this is not a serial port", "das ist keine serielle Schnittstelle", "это не последовательный порт"))
        for (i in 0 until device.interfaceCount) if (!conn.claimInterface(device.getInterface(i), true)) { conn.close(); throw IOException(tr("another app uses the port", "eine andere App benutzt die Schnittstelle", "порт занят другим приложением")) }
        val ends = (0 until data.endpointCount).map { data.getEndpoint(it) }.filter { it.type == UsbConstants.USB_ENDPOINT_XFER_BULK }
        out = ends.first { it.direction == UsbConstants.USB_DIR_OUT }; val inp = ends.first { it.direction == UsbConstants.USB_DIR_IN }
        conn.controlTransfer(0x21, 0x22, 3, 0, null, 0, 500)                 // the port is open
        Thread({ pump(inp) }, "usb").apply { priority = Thread.MAX_PRIORITY; isDaemon = true }.start()
    }
    private fun pump(inp: UsbEndpoint) {
        try {
            val all = List(4) { UsbRequest().apply { if (!initialize(conn, inp)) throw IOException(tr("USB did not open", "USB ließ sich nicht öffnen", "USB не открылся")); val b = ByteBuffer.allocateDirect(16384); clientData = b; if (!queue(b)) throw IOException(tr("USB cannot be read", "USB lässt sich nicht lesen", "USB не читается")) } }
            while (!closed) {
                val r = conn.requestWait() ?: break; val b = r.clientData as ByteBuffer; val d = ByteArray(b.position()); b.flip(); b.get(d); feed(d); b.clear(); if (!r.queue(b)) break
            }
            if (!closed) all.forEach { it.close() }
        } catch (e: Exception) { fail("USB: ${e.message}") }
        fail(tr("the cable is unplugged", "Kabel abgezogen", "кабель отключён"))
    }
    override fun write(b: ByteArray) { if (conn.bulkTransfer(out, b, b.size, 1000) != b.size) throw IOException(tr("the device takes no commands", "das Gerät nimmt keine Befehle an", "прибор не принимает команды")) }
    override fun close() { closed = true; conn.controlTransfer(0x21, 0x22, 0, 0, null, 0, 200); conn.close(); fail(tr("closed", "geschlossen", "закрыто")) }
}
