library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity conv2d_axis is
  generic (
    NPIX    : integer := 4;    
    BANK_AW : integer := 12;   
    FIFO_AW : integer := 6     
  );
  port (
    aclk          : in  std_logic;
    aresetn       : in  std_logic;

    s_axis_tdata  : in  std_logic_vector(31 downto 0);
    s_axis_tvalid : in  std_logic;
    s_axis_tready : out std_logic;
    s_axis_tlast  : in  std_logic;
    s_axis_tkeep  : in  std_logic_vector(3 downto 0);

    m_axis_tdata  : out std_logic_vector(31 downto 0);
    m_axis_tvalid : out std_logic;
    m_axis_tready : in  std_logic;
    m_axis_tlast  : out std_logic;
    m_axis_tkeep  : out std_logic_vector(3 downto 0);

    cfg_in        : in  std_logic_vector(31 downto 0);
    status_out    : out std_logic_vector(31 downto 0)
  );
end conv2d_axis;

architecture rtl of conv2d_axis is

  attribute X_INTERFACE_INFO : string;
  attribute X_INTERFACE_PARAMETER : string;
  attribute X_INTERFACE_INFO of aclk : signal is "xilinx.com:signal:clock:1.0 aclk CLK";
  attribute X_INTERFACE_PARAMETER of aclk : signal is "ASSOCIATED_BUSIF s_axis:m_axis, ASSOCIATED_RESET aresetn";
  attribute X_INTERFACE_INFO of aresetn : signal is "xilinx.com:signal:reset:1.0 aresetn RST";
  attribute X_INTERFACE_PARAMETER of aresetn : signal is "POLARITY ACTIVE_LOW";

  type addr_arr_t is array (0 to 4) of unsigned(BANK_AW-1 downto 0);
  type data_arr_t is array (0 to 4) of std_logic_vector(31 downto 0);
  type row_arr_t  is array (0 to 4) of signed(11 downto 0);
  type win_t      is array (0 to 4) of std_logic_vector(95 downto 0);
  type lanewin_t  is array (0 to 3) of std_logic_vector(199 downto 0);
  type fifo_mem_t is array (0 to 2**FIFO_AW - 1) of std_logic_vector(31 downto 0);

  function radd(a : integer; b : integer) return integer is
  begin
    if a + b >= 5 then
      return a + b - 5;
    else
      return a + b;
    end if;
  end function;

  function lane_win(w : win_t; lane : integer) return std_logic_vector is
    variable r : std_logic_vector(199 downto 0);
    variable k : integer;
  begin
    for d in 0 to 4 loop
      for c in 0 to 4 loop
        k := lane + 2 + c;
        r(8*(d*5+c)+7 downto 8*(d*5+c)) := w(d)(8*k+7 downto 8*k);
      end loop;
    end loop;
    return r;
  end function;

  constant CORE_LATENCY : integer := 19;
  constant NGRP : integer := 4 / NPIX;    
  constant FIFO_MARGIN : integer := CORE_LATENCY + 8;


  type state_t is (S_IDLE, S_RUN);
  signal st : state_t;

  signal kid_r   : std_logic_vector(3 downto 0);
  signal ww_r    : unsigned(7 downto 0);   
  signal h_r     : unsigned(9 downto 0);   
  signal total_r : unsigned(17 downto 0);  

  signal s_ready_i : std_logic;
  signal ld_hs     : std_logic;
  signal ld_col    : unsigned(7 downto 0);
  signal ld_bank   : integer range 0 to 4;
  signal ld_base   : unsigned(BANK_AW-1 downto 0);
  signal ld_rows   : unsigned(9 downto 0);
  signal ld_done   : std_logic;
  signal wr_addr   : unsigned(BANK_AW-1 downto 0);
  signal bank_we   : std_logic_vector(4 downto 0);

  signal rd_addr  : addr_arr_t;
  signal rd_data  : data_arr_t;
  signal y_r      : unsigned(9 downto 0);   
  signal j_r      : unsigned(7 downto 0);   
  signal rot      : integer range 0 to 4;   
  signal bbase    : addr_arr_t;             
  signal brow     : row_arr_t;            
  signal tv       : std_logic_vector(4 downto 0); 
  signal cmp_done : std_logic;
  signal hold     : integer range 0 to 3;
  signal rows_ok  : std_logic;
  signal fifo_ok  : std_logic;
  signal issue    : std_logic;

  signal s1_v   : std_logic;
  signal s1_j   : unsigned(7 downto 0);
  signal s1_rot : integer range 0 to 4;
  signal s1_tv  : std_logic_vector(4 downto 0);

  signal win : win_t;
  signal w_v : std_logic;
  signal lw  : lanewin_t;

  signal fifo_push : std_logic;
  signal fifo_din  : std_logic_vector(31 downto 0);
  signal fifo_mem  : fifo_mem_t;
  signal wr_ptr    : unsigned(FIFO_AW-1 downto 0);
  signal rd_ptr    : unsigned(FIFO_AW-1 downto 0);
  signal fifo_cnt  : unsigned(FIFO_AW downto 0);
  signal m_valid_i : std_logic;
  signal pop       : std_logic;
  signal out_cnt   : unsigned(17 downto 0);

  signal cyc      : unsigned(31 downto 0);
  signal status_r : unsigned(31 downto 0);

begin

  s_ready_i     <= '1' when st = S_RUN and ld_done = '0' else '0';
  s_axis_tready <= s_ready_i;
  ld_hs         <= s_ready_i and s_axis_tvalid;
  wr_addr       <= ld_base + resize(ld_col, BANK_AW);

  g_banks : for b in 0 to 4 generate
    bank_we(b) <= '1' when (ld_hs = '1' and ld_bank = b) else '0';
    rd_addr(b) <= bbase(b) + resize(j_r, BANK_AW);

    u_ram : entity work.bank_ram
      generic map (AW => BANK_AW)
      port map (
        clk   => aclk,
        we    => bank_we(b),
        waddr => wr_addr,
        wdata => s_axis_tdata,
        raddr => rd_addr(b),
        rdata => rd_data(b)
      );
  end generate;

  rows_ok <= '1' when (ld_done = '1') or (resize(ld_rows, 11) >= resize(y_r, 11) + 3) else '0';
  fifo_ok <= '1' when fifo_cnt < to_unsigned(2**FIFO_AW - FIFO_MARGIN, FIFO_AW + 1) else '0';
  issue   <= '1' when st = S_RUN and cmp_done = '0' and rows_ok = '1' and fifo_ok = '1' and hold = 0
             else '0';

  p_tv : process (rot, brow, h_r)
    variable b : integer range 0 to 4;
  begin
    for d in 0 to 4 loop
      b := radd(rot, d);
      if brow(b) >= 0 and brow(b) < signed(resize(h_r, 12)) then
        tv(d) <= '1';
      else
        tv(d) <= '0';
      end if;
    end loop;
  end process;

  p_ctrl : process (aclk)
  begin
    if rising_edge(aclk) then
      if aresetn = '0' then
        st       <= S_IDLE;
        ld_done  <= '1';
        cmp_done <= '1';
        hold     <= 0;
        s1_v     <= '0';
        status_r <= (others => '0');
        cyc      <= (others => '0');
      else
        s1_v <= issue;
        if issue = '1' then
          s1_j   <= j_r;
          s1_rot <= rot;
          s1_tv  <= tv;
        end if;

        case st is
          when S_IDLE =>
            if s_axis_tvalid = '1' then
              kid_r   <= cfg_in(3 downto 0);
              ww_r    <= unsigned(cfg_in(13 downto 6));
              h_r     <= unsigned(cfg_in(23 downto 14));
              total_r <= unsigned(cfg_in(13 downto 6)) * unsigned(cfg_in(23 downto 14));

              ld_col  <= (others => '0');
              ld_bank <= 0;
              ld_base <= (others => '0');
              ld_rows <= (others => '0');
              ld_done <= '0';

              y_r      <= (others => '0');
              j_r      <= (others => '0');
              rot      <= 3;
              hold     <= 0;
              cmp_done <= '0';
              brow(0)  <= to_signed(0, 12);
              brow(1)  <= to_signed(1, 12);
              brow(2)  <= to_signed(2, 12);
              brow(3)  <= to_signed(-2, 12);
              brow(4)  <= to_signed(-1, 12);
              bbase(0) <= (others => '0');
              bbase(1) <= (others => '0');
              bbase(2) <= (others => '0');
              bbase(3) <= to_unsigned(0, BANK_AW) - resize(unsigned(cfg_in(13 downto 6)), BANK_AW);
              bbase(4) <= to_unsigned(0, BANK_AW) - resize(unsigned(cfg_in(13 downto 6)), BANK_AW);

              out_cnt <= (others => '0');
              cyc     <= (others => '0');
              st      <= S_RUN;
            end if;

          when S_RUN =>
            cyc <= cyc + 1;
            if ld_hs = '1' then
              if ld_col = ww_r - 1 then
                ld_col  <= (others => '0');
                ld_rows <= ld_rows + 1;
                if ld_rows + 1 = h_r then
                  ld_done <= '1';
                end if;
                if ld_bank = 4 then
                  ld_bank <= 0;
                  ld_base <= ld_base + resize(ww_r, BANK_AW);
                else
                  ld_bank <= ld_bank + 1;
                end if;
              else
                ld_col <= ld_col + 1;
              end if;
            end if;

            if issue = '1' then
              if j_r = ww_r then
                j_r <= (others => '0');
                y_r <= y_r + 1;
                if y_r = h_r - 1 then
                  cmp_done <= '1';
                end if;
                bbase(rot) <= bbase(rot) + resize(ww_r, BANK_AW);
                brow(rot)  <= brow(rot) + 5;
                rot        <= radd(rot, 1);
              else
                j_r <= j_r + 1;
              end if;
              if NGRP > 1 and j_r /= 0 then
                hold <= NGRP - 1;
              end if;
            elsif hold /= 0 then
              hold <= hold - 1;
            end if;

            if pop = '1' then
              if out_cnt = total_r - 1 then
                status_r <= cyc + 1;
                st       <= S_IDLE;
              else
                out_cnt <= out_cnt + 1;
              end if;
            end if;
        end case;
      end if;
    end if;
  end process;

  p_win : process (aclk)
    variable b  : integer range 0 to 4;
    variable nw : std_logic_vector(31 downto 0);
  begin
    if rising_edge(aclk) then
      if aresetn = '0' then
        w_v <= '0';
      else
        w_v <= '0';
        if s1_v = '1' then
          for d in 0 to 4 loop
            b := radd(s1_rot, d);
            if s1_tv(d) = '1' and s1_j /= ww_r then
              nw := rd_data(b);
            else
              nw := (others => '0');
            end if;
            if s1_j = 0 then
              win(d) <= nw & x"0000000000000000";
            else
              win(d) <= nw & win(d)(95 downto 32);
            end if;
          end loop;
          if s1_j /= 0 then
            w_v <= '1';   
          end if;
        end if;
      end if;
    end if;
  end process;

  g_lw : for L in 0 to 3 generate
    lw(L) <= lane_win(win, L);
  end generate;

  g_dp : block
    type pix_arr_t  is array (0 to NPIX-1) of std_logic_vector(7 downto 0);
    type win_arr_t  is array (0 to NPIX-1) of std_logic_vector(199 downto 0);
    type byte4_t    is array (0 to 3) of std_logic_vector(7 downto 0);
    type tag_arr_t  is array (0 to NPIX-1) of std_logic_vector(1 downto 0);
    signal grp_busy : std_logic;
    signal grp_cnt  : integer range 0 to 3;
    signal grp_sel  : integer range 0 to 3;
    signal grp_tag  : std_logic_vector(1 downto 0);
    signal core_v   : std_logic;
    signal core_win : win_arr_t;
    signal ov       : std_logic_vector(NPIX-1 downto 0);
    signal otag     : std_logic_vector(1 downto 0);
    signal otags    : tag_arr_t;
    signal res      : pix_arr_t;
    signal pk       : byte4_t;
    signal word     : byte4_t;
  begin
    grp_sel <= 0 when w_v = '1' else grp_cnt;
    grp_tag <= std_logic_vector(to_unsigned(grp_sel, 2));
    core_v  <= w_v or grp_busy;

    p_grp : process (aclk)
    begin
      if rising_edge(aclk) then
        if aresetn = '0' then
          grp_busy <= '0';
          grp_cnt  <= 0;
        elsif w_v = '1' then
          if NGRP > 1 then
            grp_busy <= '1';
            grp_cnt  <= 1;
          end if;
        elsif grp_busy = '1' then
          if grp_cnt = NGRP - 1 then
            grp_busy <= '0';
          else
            grp_cnt <= grp_cnt + 1;
          end if;
        end if;
      end if;
    end process;

    g_core : for k in 0 to NPIX-1 generate
      core_win(k) <= lw(grp_sel * NPIX + k);

      u_core : entity work.conv_core
        port map (
          clk       => aclk,
          rst_n     => aresetn,
          kid       => kid_r,
          in_valid  => core_v,
          in_tag    => grp_tag,
          in_win    => core_win(k),
          out_valid => ov(k),
          out_tag   => otags(k),
          out_pix   => res(k)
        );
    end generate;

    otag <= otags(0);

    p_pack : process (aclk)
      variable g : integer range 0 to 3;
    begin
      if rising_edge(aclk) then
        if ov(0) = '1' then
          g := to_integer(unsigned(otag));
          for k in 0 to NPIX-1 loop
            if g * NPIX + k <= 3 then
              pk(g * NPIX + k) <= res(k);
            end if;
          end loop;
        end if;
      end if;
    end process;

    g_word : for b in 0 to 3 generate
      g_last : if b >= (NGRP - 1) * NPIX generate
        word(b) <= res(b - (NGRP - 1) * NPIX);
      end generate;
      g_prev : if b < (NGRP - 1) * NPIX generate
        word(b) <= pk(b);
      end generate;
    end generate;

    fifo_push <= '1' when (ov(0) = '1' and to_integer(unsigned(otag)) = NGRP - 1) else '0';
    fifo_din  <= word(3) & word(2) & word(1) & word(0);
  end block;

  m_valid_i <= '1' when fifo_cnt /= 0 else '0';
  pop       <= m_valid_i and m_axis_tready;

  p_fifo : process (aclk)
  begin
    if rising_edge(aclk) then
      if fifo_push = '1' then
        fifo_mem(to_integer(wr_ptr)) <= fifo_din;
      end if;
      if aresetn = '0' then
        wr_ptr   <= (others => '0');
        rd_ptr   <= (others => '0');
        fifo_cnt <= (others => '0');
      else
        if fifo_push = '1' then
          wr_ptr <= wr_ptr + 1;
        end if;
        if pop = '1' then
          rd_ptr <= rd_ptr + 1;
        end if;
        if fifo_push = '1' and pop = '0' then
          fifo_cnt <= fifo_cnt + 1;
        elsif fifo_push = '0' and pop = '1' then
          fifo_cnt <= fifo_cnt - 1;
        end if;
      end if;
    end if;
  end process;

  m_axis_tdata  <= fifo_mem(to_integer(rd_ptr));
  m_axis_tvalid <= m_valid_i;
  m_axis_tlast  <= '1' when out_cnt = total_r - 1 else '0';
  m_axis_tkeep  <= "1111";

  status_out <= std_logic_vector(to_unsigned(NPIX, 4)) & std_logic_vector(status_r(27 downto 0));

end rtl;
