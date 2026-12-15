// Chip ROM address layout only. Hosts own all firmware filenames and identity data.
export const sn95303Rom={cpu:'S9KE',addressUnit:'16-bit-word',
  low:{bytes:32768,startWord:0,limitWord:0x4000},
  high:{bytes:98304,startWord:0x280000,limitWord:0x28c000},
  hardwareValidated:false,
} as const;
