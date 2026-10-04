import sigrokdecode as srd

class Decoder(srd.Decoder):
    api_version = 3
    id = 'festool_ctf'
    name = 'Festool CT-F'
    longname = 'Festool CT-F I/M Manchester Decoder'
    desc = 'Decodes Festool 202097 CT-F I/M OOK Manchester protocol.'
    license = 'gplv2+'
    inputs = ['logic']
    outputs = ['ook']
    tags = ['Wireless', 'OOK', 'Festool']
    
    channels = (
        {'id': 'data', 'name': 'Data', 'desc': 'Serial data line'},
    )
    annotations = (
        ('break', 'Break'),
        ('sync', 'Sync / Start bit'),
        ('bit', 'Bit'),
        ('byte', 'Byte'),
        ('warning', 'Warning'),
    )
    annotation_rows = (
        ('framing', 'Framing', (0, 1, 4)),
        ('bits', 'Bits', (2,)),
        ('bytes', 'Bytes', (3,)),
    )
    options = (
        {'id': 'invert', 'desc': 'Invert data', 'default': 'no',
         'values': ('no', 'yes')},
    )

    def __init__(self):
        self.reset()

    def reset(self):
        self.samplerate = None
        self.state = 'IDLE'
        self.last_edge_sample = 0
        self.break_start = 0
        self.mab_start = 0
        self.last_center_sample = 0
        self.byte_start_sample = 0
        self.msg_value = 0
        self.bit_count = 0

    def metadata(self, key, value):
        if key == srd.SRD_CONF_SAMPLERATE:
            self.samplerate = value

    def start(self):
        self.out_ann = self.register(srd.OUTPUT_ANN)
        self.invert = self.options['invert']

    def putx(self, start, end, ann_type, text):
        self.put(start, end, self.out_ann, [ann_type, [text]])

    def decode(self):
        if not self.samplerate:
            return

        t_bit       = int(0.001000 * self.samplerate)
        t_qbit      = int(0.000250 * self.samplerate)
        t_3qbit     = int(0.000750 * self.samplerate)
        t_5qbit     = int(0.001250 * self.samplerate)
        t_break_min = int(0.001750 * self.samplerate)
        t_break_max = int(0.002250 * self.samplerate)

        while True:
            pin = self.wait({0: 'e'})
            pinstate = pin[0]
            
            if self.invert == 'yes':
                pinstate = int(not pinstate)
            
            sample = self.samplenum
            delta = sample - self.last_edge_sample

            if self.state == 'IDLE':
                if pinstate == 0:
                    self.state = 'BREAK'
                    self.break_start = self.last_edge_sample

            elif self.state == 'BREAK':
                if pinstate == 1:
                    if t_break_min <= delta <= t_break_max:
                        self.putx(self.break_start, sample, 0, 'BREAK')
                        self.state = 'MAB'
                        self.mab_start = sample
                    else:
                        self.state = 'IDLE'
                        if pinstate == 0:
                            self.state = 'BREAK'
                            self.break_start = sample

            elif self.state == 'MAB':
                if pinstate == 0:
                    if delta >= t_3qbit:
                        self.putx(self.mab_start, sample, 1, 'SYNC (Start=0)')
                        self.state = 'DATA'
                        self.last_center_sample = sample
                        self.bit_count = 0
                        self.msg_value = 0
                        self.byte_start_sample = sample
                    else:
                        self.putx(sample, sample, 4, 'MAB Error')
                        self.state = 'IDLE'

            elif self.state == 'DATA':
                delta_center = sample - self.last_center_sample

                if (t_bit - t_qbit) <= delta_center <= (t_bit + t_qbit):
                    bit_val = 1 if pinstate == 1 else 0
                    self.putx(self.last_center_sample, sample, 2, str(bit_val))

                    if bit_val == 1:
                        self.msg_value |= (1 << self.bit_count)

                    self.bit_count += 1
                    self.last_center_sample = sample

                    if self.bit_count % 8 == 0:
                        byte_val = (self.msg_value >> (self.bit_count - 8)) & 0xFF
                        # Ersetzt durch .format() für Python < 3.6 Kompatibilität
                        byte_str = '0x{:02X}'.format(byte_val)
                        self.putx(self.byte_start_sample, sample, 3, byte_str)
                        self.byte_start_sample = sample

                    if self.bit_count >= 32:
                        self.state = 'IDLE'

                elif delta_center > t_5qbit:
                    self.state = 'IDLE'
                    if pinstate == 0:
                        self.state = 'BREAK'
                        self.break_start = sample

            self.last_edge_sample = sample