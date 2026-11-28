module e16_regression;
  bit clock, reset, valid, vm;
  bit [7:0] vl;
  bit [3:0] sew;
  bit [127:0] a, b, old_vd, mask;
  wire [127:0] result;

  VDotFu dut (
    .clock(clock), .reset(reset), .io_in_valid(valid),
    .io_in_bits_info_vm(vm), .io_in_bits_info_ta(1'b0),
    .io_in_bits_info_vl(vl), .io_in_bits_info_vstart(7'd0),
    .io_in_bits_vdType(sew), .io_in_bits_vs1(a), .io_in_bits_vs2(b),
    .io_in_bits_old_vd(old_vd), .io_in_bits_mask(mask), .io_out_vd(result)
  );

  task automatic tick;
    #5 clock = 1;
    #5 clock = 0;
  endtask

  task automatic request(input bit e16, input bit [7:0] count,
                         input bit masked, input bit [127:0] seed);
    valid = 1;
    sew = {3'b000, e16};
    vl = count;
    vm = !masked;
    mask = 128'h92; // Select lanes 1, 4 and 7.
    old_vd = seed;
    for (int i = 0; i < 8; i++) begin
      a[i*16 +: 16] = 16'(i + 1);
      b[i*16 +: 16] = 16'hffff;
    end
    if (!e16) begin
      a = {16{8'h02}};
      b = {16{8'hfd}};
    end
    tick();
  endtask

  task automatic idle;
    valid = 0;
    tick();
  endtask

  task automatic check_result(input string label_text, input bit [127:0] expected);
    if (result !== expected)
      $fatal(1, "%s got %h expected %h", label_text, result, expected);
    $display("PASS %s result=%h", label_text, result);
  endtask

  task automatic check_vlen256(input int active_lanes, input bit [31:0] lane_mask,
                              input bit [31:0] seed);
    bit [255:0] full_a, full_b;
    bit [31:0] expected, accumulator;
    int lhs, rhs, chunk_vl;

    expected = seed;
    for (int lane = 0; lane < 32; lane++) begin
      lhs = lane % 2 == 0 ? -128 + lane : 127 - lane;
      rhs = lane - 16;
      full_a[lane*8 +: 8] = 8'(lhs);
      full_b[lane*8 +: 8] = 8'(rhs);
      if (lane < active_lanes && lane_mask[lane])
        expected += 32'(lhs * rhs);
    end

    accumulator = seed;
    for (int chunk = 0; chunk < 2; chunk++) begin
      chunk_vl = active_lanes - 16 * chunk;
      if (chunk_vl < 0)
        chunk_vl = 0;
      if (chunk_vl > 16)
        chunk_vl = 16;
      valid = 1;
      sew = 0;
      vl = 8'(chunk_vl);
      vm = 0;
      mask = {112'd0, lane_mask[chunk*16 +: 16]};
      a = full_a[chunk*128 +: 128];
      b = full_b[chunk*128 +: 128];
      old_vd = {96'd0, accumulator};
      tick();
      idle();
      accumulator = result[31:0];
    end
    check_result($sformatf("VLEN=256 tiled E8 vl=%0d mask=%h seed=%h",
                           active_lanes, lane_mask, seed), {96'd0, expected});
  endtask

  initial begin
    reset = 1;
    tick();
    reset = 0;
    if ($test$plusargs("force_collision")) begin
      request(1, 8, 0, 0);
      request(0, 16, 0, 0);
      $fatal(1, "collision assertion did not fire");
    end

    request(1, 4, 0, 20);
    idle();
    check_result("E16 vl=4", 10);
    request(1, 5, 0, 20);
    idle();
    check_result("E16 to E16 with one idle cycle, vl=5", 5);
    request(1, 8, 1, 128'h112233445566778899aabbcc00000014);
    idle();
    check_result("E16 vl=8, mask across halves, old vd retained",
                 128'h112233445566778899aabbcc00000005);
    request(0, 16, 0, 100);
    idle();
    check_result("E16 to E8 with one idle cycle", 4);
    request(1, 8, 0, 4);
    idle();
    check_result("E16 vl=8, signed result wraps modulo 2^32", 128'hffffffe0);
    check_vlen256(32, 32'hffffffff, 32'd37);
    check_vlen256(32, 32'h00018000, 32'h7fffffff);
    check_vlen256(17, 32'h00038000, 32'hffffffff);
    check_vlen256(16, 32'h00018000, 32'd123);
    $finish;
  end
endmodule

// The published generated VDotFu references VDotCore for E32. This bench
// exercises only E8/E16, whose datapath uses the published K07.sv.
module VDotCore(input [127:0] io_vs1, io_vs2, io_vdOld,
                input [1:0] io_sew, output [31:0] io_result);
  assign io_result = 32'hbad0bad0;
endmodule

// Standalone equivalent of the full-core assertion hook.
task automatic xs_assert_v2(input string file_name, input int line_number);
  $fatal(1, "RTL assertion at %s:%0d", file_name, line_number);
endtask
