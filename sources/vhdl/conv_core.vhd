library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.kernels_pkg.all;

entity conv_core is
  port (
    clk       : in  std_logic;
    rst_n     : in  std_logic;
    kid       : in  std_logic_vector(3 downto 0);    
    in_valid  : in  std_logic;
    in_tag    : in  std_logic_vector(1 downto 0);     
    in_win    : in  std_logic_vector(199 downto 0);   
    out_valid : out std_logic;
    out_tag   : out std_logic_vector(1 downto 0);
    out_pix   : out std_logic_vector(7 downto 0)
  );
end conv_core;

architecture rtl of conv_core is
  constant LAT : integer := 19;    
  constant W   : integer := 20;     

  type mag_arr_t  is array (0 to 24) of std_logic_vector(5 downto 0);
  type prod_arr_t is array (0 to 24) of std_logic_vector(13 downto 0);
  type t0_t is array (0 to 25) of std_logic_vector(W-1 downto 0);
  type t1_t is array (0 to 12) of std_logic_vector(W-1 downto 0);
  type t2_t is array (0 to 6)  of std_logic_vector(W-1 downto 0);
  type t3_t is array (0 to 3)  of std_logic_vector(W-1 downto 0);
  type t4_t is array (0 to 1)  of std_logic_vector(W-1 downto 0);
  type r9_t  is array (0 to 8) of std_logic_vector(8 downto 0);
  type q8_t  is array (0 to 8) of std_logic_vector(7 downto 0);
  type b8_t  is array (0 to 8) of std_logic_vector(7 downto 0);
  type tag_t is array (1 to LAT) of std_logic_vector(1 downto 0);

  signal mag_r   : mag_arr_t;
  signal sgn_r   : std_logic_vector(24 downto 0);
  signal neg_r   : std_logic_vector(W-1 downto 0);
  signal div_r   : std_logic_vector(8 downto 0);
  signal rnd_r   : std_logic_vector(15 downto 0);
  signal abs_r   : std_logic;
  signal isdiv_r : std_logic;

  signal prod : prod_arr_t;

  signal t0     : t0_t;
  signal s1, t1 : t1_t;
  signal s2, t2 : t2_t;
  signal s3, t3 : t3_t;
  signal s4, t4 : t4_t;
  signal s5, t5 : std_logic_vector(W-1 downto 0);

  signal acc_inv : std_logic_vector(W-1 downto 0);
  signal acc_neg : std_logic_vector(W-1 downto 0);
  signal acc9    : std_logic_vector(W-1 downto 0);

  signal x_add   : std_logic_vector(15 downto 0);
  constant ZERO_W : std_logic_vector(W-1 downto 0) := (others => '0');

  signal rem_r   : r9_t;    
  signal q_r     : q8_t;     
  signal xlo_r   : b8_t;    
  signal byp_d   : b8_t;     
  signal neg_d   : std_logic_vector(8 downto 0);
  signal rem_n   : r9_t;
  signal qbit    : std_logic_vector(7 downto 0);

  signal pix_r   : std_logic_vector(7 downto 0);

  signal vsh : std_logic_vector(1 to LAT);
  signal gsh : tag_t;
begin

  p_kernel : process (clk)
    variable k : integer range 0 to 15;
  begin
    if rising_edge(clk) then
      k := to_integer(unsigned(kid));
      for i in 0 to 24 loop
        mag_r(i) <= std_logic_vector(to_unsigned(KERNELS(k).mag(i), 6));
      end loop;
      sgn_r <= KERNELS(k).sgn;
      neg_r <= std_logic_vector(to_unsigned(KERNELS(k).neg, W));
      rnd_r <= std_logic_vector(to_unsigned(KERNELS(k).rnd, 16));
      abs_r <= KERNELS(k).absf;
      if KERNELS(k).div = 256 then
        div_r <= "100000000";
      else
        div_r <= std_logic_vector(to_unsigned(KERNELS(k).div, 9));
      end if;
      if KERNELS(k).div > 1 then
        isdiv_r <= '1';
      else
        isdiv_r <= '0';
      end if;
    end if;
  end process;

  g_mul : for i in 0 to 24 generate
    u_mul : entity work.mul_shift_add
      port map (
        clk  => clk,
        p    => in_win(8*i+7 downto 8*i),
        m    => mag_r(i),
        prod => prod(i)
      );
  end generate;

  g_term : for i in 0 to 24 generate
    t0(i) <= ("000000" & prod(i)) when sgn_r(i) = '0'
             else not ("000000" & prod(i));
  end generate;
  t0(25) <= neg_r;    

  g_l1 : for k in 0 to 12 generate
    u_add : entity work.cla_add generic map (N => W)
      port map (a => t0(2*k), b => t0(2*k+1), cin => '0', s => s1(k), cout => open);
  end generate;

  g_l2 : for k in 0 to 5 generate
    u_add : entity work.cla_add generic map (N => W)
      port map (a => t1(2*k), b => t1(2*k+1), cin => '0', s => s2(k), cout => open);
  end generate;
  s2(6) <= t1(12);

  g_l3 : for k in 0 to 2 generate
    u_add : entity work.cla_add generic map (N => W)
      port map (a => t2(2*k), b => t2(2*k+1), cin => '0', s => s3(k), cout => open);
  end generate;
  s3(3) <= t2(6);

  g_l4 : for k in 0 to 1 generate
    u_add : entity work.cla_add generic map (N => W)
      port map (a => t3(2*k), b => t3(2*k+1), cin => '0', s => s4(k), cout => open);
  end generate;

  u_l5 : entity work.cla_add generic map (N => W)
    port map (a => t4(0), b => t4(1), cin => '0', s => s5, cout => open);

  acc_inv <= not t5;
  u_neg : entity work.cla_add generic map (N => W)
    port map (a => acc_inv, b => ZERO_W, cin => '1', s => acc_neg, cout => open);

  u_rnd : entity work.cla_add generic map (N => 16)
    port map (a => acc9(15 downto 0), b => rnd_r, cin => '0', s => x_add, cout => open);

  g_div : for k in 0 to 7 generate
    u_div : entity work.div_stage
      port map (
        r_in  => rem_r(k),
        xbit  => xlo_r(k)(7),      
        d     => div_r,
        r_out => rem_n(k),
        q     => qbit(k)
      );
  end generate;

  p_pipe : process (clk)
  begin
    if rising_edge(clk) then
      t1 <= s1;
      t2 <= s2;
      t3 <= s3;
      t4 <= s4;
      t5 <= s5;

      if abs_r = '1' and t5(W-1) = '1' then
        acc9 <= acc_neg;
      else
        acc9 <= t5;
      end if;

      rem_r(0) <= '0' & x_add(15 downto 8);
      xlo_r(0) <= x_add(7 downto 0);
      q_r(0)   <= (others => '0');
      neg_d(0) <= acc9(W-1);
      if acc9(W-1) = '1' then
        byp_d(0) <= (others => '0');         
      elsif acc9(W-2 downto 8) /= ZERO_W(W-2 downto 8) then
        byp_d(0) <= (others => '1');            
      else
        byp_d(0) <= acc9(7 downto 0);
      end if;

      for k in 0 to 7 loop
        rem_r(k+1) <= rem_n(k);
        xlo_r(k+1) <= xlo_r(k)(6 downto 0) & '0';
        q_r(k+1)   <= q_r(k)(6 downto 0) & qbit(k);
        byp_d(k+1) <= byp_d(k);
        neg_d(k+1) <= neg_d(k);
      end loop;

      if isdiv_r = '0' then
        pix_r <= byp_d(8);              
      elsif neg_d(8) = '1' then
        pix_r <= (others => '0');       
      else
        pix_r <= q_r(8);                
      end if;

      if rst_n = '0' then
        vsh <= (others => '0');
      else
        vsh <= in_valid & vsh(1 to LAT-1);
      end if;
      gsh(1) <= in_tag;
      for k in 2 to LAT loop
        gsh(k) <= gsh(k-1);
      end loop;
    end if;
  end process;

  out_valid <= vsh(LAT);
  out_tag   <= gsh(LAT);
  out_pix   <= pix_r;

end rtl;
