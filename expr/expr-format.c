/******************************************************************************
*License GPLv3+: GNU GPL version 3 or later <http://gnu.org/licenses/gpl.html>*
*This is free software: you are free to change and redistribute it.           *
******************************************************************************/

/*
 * History: 2026-02-03 separated from expr.c
 * String formatter
 * Motivation: For making the printf() available in expression.
 * 	The multi-dimension(multi-argument) function that libexpr supports is like the form:
 * 	f(args[],n);
 * 	But the libc printf supports only the va_list for passing arguments, like:
 * 	f(arg0,arg1,...); or f(arg0,ap);
 * 	The printf for expression was implemented like so:
 * 		double d_printf(double *args,size_t n){
 * 			const char *fmt=cast(*args,const char *);
 * 			switch(n){
 * 				case 1:return (double)printf(fmt);
 * 				case 2:return (double)printf(fmt,args[1]);
 * 				case 3:return (double)printf(fmt,args[1],args[2]);
 * 				case 4:return (double)printf(fmt,args[1],args[2],args[3]);
 * 				case 5:return (double)printf(fmt,args[1],args[2],args[3],args[4]);
 * 				case 6:return (double)printf(fmt,args[1],args[2],args[3],args[4],args[5]);
 * 				case 7:return (double)printf(fmt,args[1],args[2],args[3],args[4],args[5],args[6]);
 * 				case 8:return (double)printf(fmt,args[1],args[2],args[3],args[4],args[5],args[6],args[7]);
 * 				default:return (double)printf("Too many args!");
 * 			}
 * 		}
 * 	It only worked for double type, and at most 7 arguments.
 * Dependencies: expr-internal.c
 */

#define _GNU_SOURCE
#ifndef _EXPR_DEFS_H_
#include <math.h>
#endif

#if (defined(EXPR_LIBC_STRING_IMPL)&&(EXPR_LIBC_STRING_IMPL))
#include <string.h>
#endif

#define EXPR_INLIB 1
#include "expr.h"

/*
	SSIZE_MIN+1: allocate fail
	SSIZE_MIN+2: no enough bufsize
	SSIZE_MIN+3: arg format error
	SSIZE_MIN+4: digit not set
	SSIZE_MIN+5: operation is unsupported
	SSIZE_MIN+128: truncate
*/
#define TRUNC_CODE EXPR_TRUNC_CODE

expr_static_assert(TRUNC_CODE<0);

#define c_trywrite(buf,sz) if(likely((r=(ssize_t)(sz))>0)){\
	r=writer(fd,(buf),(size_t)r);\
	if(unlikely(r<0))\
		return r;\
	sum+=r;\
	if(unlikely(r<(ssize_t)(sz)))\
		return TRUNC_CODE;\
}
#define c_trywrite3(buf,sz,onerr) if(likely((r=(ssize_t)(sz))>0)){\
	r=writer(fd,(buf),(size_t)r);\
	if(unlikely(r<0)){\
		onerr;\
	}\
	if(unlikely(r<(ssize_t)(sz))){\
		r=TRUNC_CODE;\
		onerr;\
	}\
	sum+=r;\
}
#define c_trywriteext(c,sz) {\
	r=writeext(writer,fd,(size_t)(sz),(c));\
	if(unlikely(r<0))\
		return r;\
	if(unlikely(r<(ssize_t)(sz))){\
		return TRUNC_CODE;\
	}\
	sum+=r;\
}
#define c_trywriteext3(c,sz,onerr) {\
	r=writeext(writer,fd,(size_t)(sz),(c));\
	if(unlikely(r<0)){\
		onerr;\
	}\
	if(unlikely(r<(ssize_t)(sz))){\
		r=TRUNC_CODE;\
		onerr;\
	}\
	sum+=r;\
}
#define xmtl mtl
#define EXPR_WCBUFSIZE 512
ssize_t expr_writec_r(expr_writer_t writer,intptr_t fd,size_t count,int c,const struct expr_memtool *restrict mtl){
	char *buf;
	ssize_t r,sum;
	if(unlikely(!count))
		return 0;
	if(unlikely(count>(size_t)SSIZE_MAX))
		return SSIZE_MIN+2;
	if(count<=EXPR_WCBUFSIZE){
		buf=xmalloc(count);
		if(unlikely(!buf))
			return SSIZE_MIN+1;
		memset(buf,c,count);
		r=writer(fd,buf,count);
		if(unlikely((size_t)r<count))
			r=TRUNC_CODE;
		xfree(buf);
		return r;
	}
	buf=xmalloc(EXPR_WCBUFSIZE);
	if(unlikely(!buf))
		return SSIZE_MIN+1;
	memset(buf,c,EXPR_WCBUFSIZE);
	sum=0;
	do {
		c_trywrite3(buf,EXPR_WCBUFSIZE,goto err);
		count-=EXPR_WCBUFSIZE;
	}while(count>EXPR_WCBUFSIZE);
	if(count){
		c_trywrite3(buf,count,goto err);
	}
	xfree(buf);
	return sum;
err:
	xfree(buf);
	return r;
}
#undef xmtl
#define xmtl flag->mtl
#define writeext(writer,fd,count,c) expr_writec_r(writer,fd,count,c,xmtl)

//#define flag_plusorspace(_f) ((_f)->bit&(UINT64_C(3)<<62))
#define flag_plus(_f) ((_f)->plus)
#define flag_space(_f) ((_f)->space)
#define flag_width(_f,_dflt) ((_f)->width_set?(_f)->width:(_dflt))
#define flag_digit(_f,_dflt) ((_f)->digit_set?(_f)->digit:(_dflt))
/*
#define flag_widthdigitmin(_f,_dflt) (\
	(_f)->width_set?(\
		((_f)->digit_set&&(_f)->digit<(_f)->width)?(_f)->digit:(_f)->width\
	):(\
		(_f)->digit_set?(_f)->digit:(_dflt)\
	)\
\)
*/
#define cwrite_common0(_s) \
	ext=(ssize_t)flag_width(flag,0)-sz;\
	if(ext>0){\
		if(flag->minus){\
			c_trywrite((_s),sz);\
			c_trywriteext((flag->zero)?'0':' ',ext);\
		}else {\
			c_trywriteext((flag->zero)?'0':' ',ext);\
			c_trywrite((_s),sz);\
		}\
		return sum;\
	}\
	return (likely(sz>0)?writer(fd,(_s),(size_t)(sz)):0)

#define cwrite_common(_s,_sz) \
	sz=(_sz);\
	cwrite_common0(_s)

ssize_t expr_converter_common(expr_writer_t writer,intptr_t fd,const void *buf,size_t size,const struct expr_writeflag *flag){
	ssize_t ext,r,sum;
	sum=0;
#define sz ((ssize_t)size)
	cwrite_common0(buf);
#undef sz
}

#ifndef EXPR_FORMAT_IGNORE_ZERO_WITH_MINUS
#define EXPR_FORMAT_IGNORE_ZERO_WITH_MINUS 1
#endif

#if (EXPR_FORMAT_IGNORE_ZERO_WITH_MINUS)
#define disable_zero_with_minus() ({if(unlikely(flag->minus))flag->zero=0;})
#else
#define disable_zero_with_minus() ((void)0)
#endif

#define write_val10_to_p(val) \
	do {\
		*(--p)=(char)('0'+val%10);\
		val/=10;\
	}while(val)
#define XUNBUF (sizeof(expr_ut)*8+8)
ssize_t expr_converter_d(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	char nbuf[XUNBUF];
	expr_ut val=(expr_ut)arg->sint;
	char *endp=nbuf+XUNBUF;
	char *p=endp,*p0;
	ssize_t ext,sum,r,sz;
	int minus;
	debug("width=%zu(%d) digit=%zd(%d)",flag->width,(int)flag->width_set,(ssize_t)flag->digit,(int)flag->digit_set);
	if(!val)
		minus=2;
	else if((expr_it)val<0){
		val=-val;
		minus=1;
	}else
		minus=0;
#define ADD_C(c) *(--p)=flag->cap?((c)&~32):((c)|32)
	if(val){
		if(flag->eq){
			if(val>(expr_ut)INT32_MAX){
				ADD_C('l');
				ADD_C('l');
			}else if(val>(expr_ut)INT16_MAX){
				ADD_C('l');
			}
		}else if(flag->suffix){
			if(sizeof(expr_ut)>sizeof(long)&&val>(expr_ut)LONG_MAX){
				ADD_C('l');
				ADD_C('l');
			}else if(val>(expr_ut)INT_MAX){
				ADD_C('l');
			}
		}
		write_val10_to_p(val);
	}else
		*(--p)='0';
	p0=p;
	switch(minus){
		case 0:
			if(flag_plus(flag))
				*(--p)='+';
			else if(flag_space(flag))
				*(--p)=' ';
			break;
		case 1:
			*(--p)='-';
			break;
		case 2:
			if(flag->plus)
				*(--p)='+';
			break;
		default:
			__builtin_unreachable();
	}
	disable_zero_with_minus();
	// the C standard forces the formatter to ignore '0' when '-' is set in number conversion.
	sum=0;
	if(flag->zero&&p<p0){
		sz=(ssize_t)(p0-p);
		c_trywrite(p,sz);
		p=p0;
	}
	cwrite_common(p,(endp-p));
}
ssize_t expr_converter_size(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	char nbuf[64];
	char dbuf[32];
	uint64_t val=(uint64_t)arg->uint;
	char *endp=nbuf+32;
	char *p=endp;
	ssize_t ext,sum,r,sz;
	int dim;
	if(val){
		uint64_t dimm1;
		size_t dig;
		dim=(63-clz64((uint64_t)val))/10;
		if(dim||flag->sharp)
			*(--p)=(flag->cap?"BKMGTPE":"bkmgtpe")[dim];
		dim*=10;
		dig=flag_digit(flag,0);
		if(unlikely(dig>32))
			dig=32;
		if(dig){
			char *dp,*dp_end;
			uint64_t r1;
			int feq;
			feq=!!flag->eq;
			dp=dbuf;
			dp_end=dbuf+dig;
			dimm1=(UINT64_C(1)<<dim)-1;
			r1=val&dimm1;
			if(!r1&&feq)
				goto no_digit;
			do {
				r1*=10;
				*(dp++)=(char)('0'+(r1>>dim));
				r1&=dimm1;
				if(!r1&&feq){
					dig=(size_t)(dp-dbuf);
					break;
				}
			}while(dp<dp_end);
			p-=dig;
			memcpy(p,dbuf,dig);
			*(--p)='.';
		}
no_digit:
		val>>=dim;
		write_val10_to_p(val);
	}else
		*(--p)='0';
	if(flag_plus(flag))
		*(--p)='+';
	else if(flag_space(flag))
		*(--p)=' ';
	disable_zero_with_minus();
	sum=0;
	cwrite_common(p,(endp-p));
}
static const char conv_btox[]={"0123456789abcdefx"};
static const char conv_btoX[]={"0123456789ABCDEFX"};
static ssize_t converter_xu(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag,uint32_t base){
	char nbuf[XUNBUF];
	expr_ut val=arg->uint,mod;
	char *endp=nbuf+XUNBUF;
	char *p=endp,*p0;
	ssize_t ext,sum,r,sz;
	int positive;
	const char *conv_str=flag->cap?conv_btoX:conv_btox;
	if(val){
		positive=1;
// C standard only ensures sizeof(int)>=2&&sizeof(long)>=4
// use '=' flag if use for generating code.
		if(flag->suffix){
			if(flag->eq){
				if(val>(expr_ut)UINT32_MAX){
					ADD_C('l');
					ADD_C('l');
				}else if(val>(expr_ut)UINT16_MAX){
					ADD_C('l');
				}
			}else {
				if(sizeof(expr_ut)>sizeof(long)&&val>(expr_ut)ULONG_MAX){
					ADD_C('l');
					ADD_C('l');
				}else if(val>(expr_ut)UINT_MAX){
					ADD_C('l');
				}
			}
			ADD_C('u');
		}else if(flag->eq){
				if(val>(expr_ut)UINT32_MAX){
					ADD_C('l');
					ADD_C('l');
					ADD_C('u');
				}else if(val>(expr_ut)INT32_MAX){
					ADD_C('l');
					ADD_C('u');
				}else if(val>(expr_ut)UINT16_MAX){
					ADD_C('l');
				}else if(val>(expr_ut)INT16_MAX){
					ADD_C('u');
				}
		}
		do {
			mod=val%base;
			val/=base;
			*(--p)=(char)conv_str[mod];
		}while(val);
	}else {
		positive=0;
		if(flag->suffix){
			ADD_C('u');
		}
		*(--p)='0';
	}
	p0=p;
	if(positive&&flag->sharp){
		switch(base){
			case 2:
				*(--p)=flag->cap?'B':'b';
				*(--p)='0';
				break;
			case 8:
				*(--p)='0';
				break;
			case 16:
				*(--p)=flag->cap?'X':'x';
				*(--p)='0';
				break;
			default:
				break;
		}
	}
	switch(positive){
		case 1:
			if(flag_plus(flag))
				*(--p)='+';
			else if(flag_space(flag))
				*(--p)=' ';
			break;
		case 0:
			if(flag->plus)
				*(--p)='+';
			break;
		default:
			__builtin_unreachable();
	}
	disable_zero_with_minus();
	sum=0;
	if(flag->zero&&p<p0){
		sz=(ssize_t)(p0-p);
		c_trywrite(p,sz);
		p=p0;
	}
	cwrite_common(p,(endp-p));
}
#define conv_x(name,base) \
ssize_t expr_converter_##name(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){\
	return converter_xu(writer,fd,arg,flag,base);\
}
conv_x(x81,16);
conv_x(x82,2);
conv_x(x83,3);
conv_x(x84,4);
conv_x(x85,5);
conv_x(x86,6);
conv_x(x87,7);
conv_x(x88,8);
conv_x(x89,9);
conv_x(x8a,10);
conv_x(x8b,11);
conv_x(x8c,12);
conv_x(x8d,13);
conv_x(x8e,14);
conv_x(x8f,15);

#ifndef EXPR_FORMAT_NOFLOAT
#define EXPR_FORMAT_NOFLOAT 0
#endif

#if !(EXPR_FORMAT_NOFLOAT)

//#define extint_left(i,l,b) expr_extint_left(i,(size_t)(l),(uint64_t)(b))
//#define extint_right(i,l,b) expr_extint_right(i,(size_t)(l),(uint64_t)(b))
//#define extint_mul(i,l,m,w) expr_extint_mul(i,(size_t)(l),m,w)
/*
#define extint_mirror(buf,size) ({\
	volatile char *_buf=(buf);\
	volatile char *_out=_buf+(size)-1;\
	char _swapbuf;\
	while(_out>_buf){\
		_swapbuf=*_out;\
		*_out=*_buf;\
		*_buf=_swapbuf;\
		--_out;\
		++_buf;\
	}\
})
*/
// warning on gcc 13.3.0 if no volatile
#define writeext_f \
	debug("width=%zu,sz=%zd",width,sz);\
	ext=(ssize_t)width-sz;\
	if(ext>0){\
		c_trywriteext((flag->zero)?'0':' ',ext);\
	}
#define write_sign_to_p(_neg) \
		if(_neg){\
			*(p++)='-';\
		}else {\
			if(flag_plus(flag))\
				*(p++)='+';\
			else if(flag_space(flag))\
				*(p++)=' ';\
		}
#define write_sign_to_np(_neg) \
		if(_neg){\
			*(--np)='-';\
		}else {\
			if(flag_plus(flag))\
				*(--np)='+';\
			else if(flag_space(flag))\
				*(--np)=' ';\
		}
static ssize_t converteru_plain(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag,uint32_t base,struct expr_gcvt_workspace *ws,size_t nsize,int expo){
	union {
		double val;
		char *p1;
	} un;
	char *endp;
	char *p,*np;
	ssize_t ext,sum,r,sz;
	size_t digit;
	const char *_conv_str=flag->cap?conv_btoX:conv_btox;
	int16_t v;
	uint8_t positive,nonzero,fminus,feq;
	disable_zero_with_minus();
	sum=0;
	un.val=arg->dbl;
	if(unlikely(!expr_isfinite(un.val))){
		p=ws->n;
		write_sign_to_p(EXPR_EDSIGN(&un.val));
		if(flag->cap)
			memcpy(p,(expr_isinf(un.val)?"INF":"NAN"),4);
		else
			memcpy(p,(expr_isinf(un.val)?"inf":"nan"),4);
		cwrite_common(ws->n,(ssize_t)(p==ws->n?3:4));
	}
	fminus=(uint8_t)!!(flag->minus);
	feq=(uint8_t)!!(flag->eq);
	digit=flag_digit(flag,6);
	if(digit>(size_t)SSIZE_MAX-1){
		digit=(size_t)SSIZE_MAX-1;
	}
	if(EXPR_EDSIGN(&un.val)){
		EXPR_EDSIGN(&un.val)=0;
		positive=0;
	}else {
		positive=1;
	}
	if(EXPR_EDUVAL(&un.val)){
		nonzero=1;
	}else {
		nonzero=0;
	}
	expr_internal_gcvt(un.val,base,nsize,ws);
	if(!flag->suffix){
		if(!expo){
			if(digit<ws->vlen)
				expr_internal_gcvt_round(ws,digit,base);
		}else {
			ext=(ssize_t)(ws->len-1);
			if(digit<(size_t)ext){
				expr_internal_gcvt_round(ws,~(digit+1),base);
			}else if(ext||*(ws->n+ws->idx)){
				if(digit<(size_t)ext+ws->vlen)
					expr_internal_gcvt_round(ws,~(digit+1),base);
			}else {
				un.p1=ws->n+ws->vidx;
				v=(int16_t)((char *)expr_internal_memnchr(un.p1,0,ws->vlen)-un.p1)+1;
				ext=(ssize_t)(digit+(size_t)v);
				if((size_t)ext<ws->vlen){
					expr_internal_gcvt_round(ws,(size_t)ext,base);
				}
			}
		}
	}
	expr_internal_gcvt_draw(ws,_conv_str);
	if(feq&&digit>ws->vlen)
		digit=ws->vlen;
	np=ws->n+ws->idx;
	p=np;
	endp=np+ws->len;
	v=(int16_t)ws->len;
	if(nonzero){
		if(flag->sharp){
			switch(base){
				case 2:
					*(--np)=flag->cap?'B':'b';
					*(--np)='0';
					break;
				case 8:
					*(--np)='0';
					break;
				case 16:
					*(--np)=flag->cap?'X':'x';
					*(--np)='0';
					break;
				default:
					break;
			}
		}
	}
	write_sign_to_np(!positive);
	ws->len=(size_t)(endp-np);
	if(!expo){
		ext=(ssize_t)(flag_width(flag,0)-ws->len);
	}else {
		ext=(ssize_t)(flag_width(flag,0)-(ws->len-(size_t)v)-1);
	}
	if(ext>0&&digit){
		ext-=(ssize_t)(digit+1);
	}
	if(expo){
		*ws->e=flag->cap?'E':'e';
		if(v>1){
			v=(int16_t)(v-(int16_t)1);
		}else {
			endp=ws->n+ws->idx;
			if(*endp!='0')
				v=0;
			else {
				if(ws->vlen){
					un.p1=ws->n+ws->vidx;
					v=(int16_t)-((char *)expr_internal_memnchr(un.p1,'0',ws->vlen)-un.p1+1);
					// it must be nonnull for ws->vlen>0
				}else {
					v=0;
				}
			}
		}
		if(v<0){
			ws->e[1]='-';
			v=-v;
		}else {
			ws->e[1]='+';
		}
		if(v>=100){
			ws->e[2]=v/100+'0';
			ws->e[3]=(v%100)/10+'0';
			ws->e[4]=v%10+'0';
			ext-=5;
			feq=5;
		}else {
			ws->e[2]=v/10+'0';
			ws->e[3]=v%10+'0';
			ext-=4;
			feq=4;
		}
	}
	if(!fminus&&ext>0){
		if(flag->zero){
			if(np<p){
				sz=(ssize_t)(p-np);
				c_trywrite(np,sz);
				np=p;
				ws->len-=(size_t)sz;
			}
			c_trywriteext('0',ext);
		}else {
			c_trywriteext(' ',ext);
		}
	}
	if(!expo){
		c_trywrite(np,ws->len);
		if(digit){
			c_trywrite(".",1);
			if(digit<=ws->vlen){
				c_trywrite(ws->n+ws->vidx,digit);
			}else {
				c_trywrite(ws->n+ws->vidx,ws->vlen);
				digit-=ws->vlen;
				c_trywriteext('0',digit);
			}
		}
	}else {
		if(ws->e[1]!='-'){
			// np<p+1
			sz=(ssize_t)(p-np+1);
			c_trywrite(np,sz);
			np=p+1;
			ws->len-=(size_t)sz;
			if(digit){
				c_trywrite(".",1);
				if(ws->len){
					if(ws->len>=digit){
						c_trywrite(np,digit);
						digit=0;
					}else {
						c_trywrite(np,ws->len);
						digit-=ws->len;
					}
				}
				if(digit){
					if(digit<=ws->vlen){
						c_trywrite(ws->n+ws->vidx,digit);
					}else {
						c_trywrite(ws->n+ws->vidx,ws->vlen);
						digit-=ws->vlen;
						c_trywriteext('0',digit);
					}
				}
			}
		}else {
			sz=(ssize_t)(p-np);
			if(sz){
				c_trywrite(np,sz);
			}
			un.p1=(ws->n+ws->vidx)+(v-1);
			c_trywrite(un.p1,1);
			if(digit){
				c_trywrite(".",1);
				ws->vlen-=(size_t)v;
				++un.p1;
				if(digit<=ws->vlen){
					c_trywrite(un.p1,digit);
				}else {
					if(ws->vlen){
						c_trywrite(un.p1,ws->vlen);
					}
					digit-=ws->vlen;
					c_trywriteext('0',digit);
				}
			}
		}
		c_trywrite(ws->e,(size_t)feq);
	}
	if(fminus&&ext>0){
		c_trywriteext((flag->zero)?'0':' ',ext);
	}
	return sum;
}
#define conv_f(_name,_base,_nsize) \
ssize_t expr_converter_##_name(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){\
	struct expr_gcvt_workspace *bufst;\
	ssize_t r;\
	bufst=xmalloc(offsetof(struct expr_gcvt_workspace,n)+(_nsize));\
	if(unlikely(!bufst))\
		return SSIZE_MIN+1;\
	r=converteru_plain(writer,fd,arg,flag,_base,bufst,_nsize,0);\
	xfree(bufst);\
	return r;\
}
#define conv_fe(_name,_base,_nsize) \
ssize_t expr_converter_##_name(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){\
	struct expr_gcvt_workspace *bufst;\
	ssize_t r;\
	bufst=xmalloc(offsetof(struct expr_gcvt_workspace,n)+(_nsize));\
	if(unlikely(!bufst))\
		return SSIZE_MIN+1;\
	r=converteru_plain(writer,fd,arg,flag,_base,bufst,_nsize,1);\
	xfree(bufst);\
	return r;\
}
#define nbuf_size(x) (((x)+1076u+23u)&~7u)
conv_f(xa1,16,nbuf_size(256));
conv_f(xa2,2,nbuf_size(1024));
conv_f(xa3,3,nbuf_size(646));
conv_f(xa4,4,nbuf_size(512));
conv_f(xa5,5,nbuf_size(441));
conv_f(xa6,6,nbuf_size(396));
conv_f(xa7,7,nbuf_size(364));
conv_f(xa8,8,nbuf_size(342));
conv_f(xa9,9,nbuf_size(323));
conv_f(xaa,10,nbuf_size(308));
conv_f(xab,11,nbuf_size(296));
conv_f(xac,12,nbuf_size(285));
conv_f(xad,13,nbuf_size(276));
conv_f(xae,14,nbuf_size(268));
conv_f(xaf,15,nbuf_size(262));

conv_fe(fe,10,nbuf_size(308));
//256,1024,646,512,441,396,364,342,323,308,296,285,276,268,262;

/*
ssize_t expr_converter_x81(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x82(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x83(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x84(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x85(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x86(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x87(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x88(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x89(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x8a(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x8b(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x8c(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x8d(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x8e(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_x8f(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}

ssize_t expr_converter_xa1(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xa2(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xa3(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xa4(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xa5(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xa6(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xa7(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xa8(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xa9(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xaa(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xab(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xac(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xad(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xae(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_xaf(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
ssize_t expr_converter_fe(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
}
*/

static ssize_t log10_floor_inaccurate(double x){
	uint64_t ix;
	ssize_t r;
	if(x<1.0/10000)
		return -5;
	if(x<1.0)
		return -1;
	ix=(uint64_t)x;
	r=0;
#define check_div(v,e) if(ix>=UINT64_C(v)){ix/=UINT64_C(v);r+=(e);}
	check_div(10000000000,10);
	check_div(100000,5);
	check_div(1000,3);
	check_div(100,2);
	return ix>=10?r+1:r;
}
ssize_t expr_converter_g(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	double val=fabs(arg->dbl);
	ssize_t vl;
	return ((val==0.0||((vl=log10_floor_inaccurate(val))>=-4&&vl<(ssize_t)flag_digit(flag,6)))?
	expr_converter_xaa:expr_converter_fe)(writer,fd,arg,((void)(flag->eq=1),flag));
}
#endif
ssize_t expr_converter_s(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	size_t len;
	ssize_t r,sum,ext,sz;
	sum=0;
	if(unlikely(!arg->str)){
		cwrite_common(flag->cap?"(NULL)":"(null)",6);
	}
	len=flag->digit_set?strnlen(arg->str,flag->digit):strlen(arg->str);
	cwrite_common(arg->str,(ssize_t)len);
}
ssize_t expr_converter_immbinary(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	size_t len=flag->digit;
	ssize_t r,sum,ext,sz;
	sum=0;
	cwrite_common(arg->str,(ssize_t)len);
}

static ssize_t converter_hb(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag,uint8_t *buf,size_t n){
	size_t len=flag->digit;
	ssize_t r,sum,ext;
	uint8_t *p,*endp,*datap;
	uint8_t data;
	uint8_t fminus=(uint8_t)!!(flag->minus),
	    fsharp=(uint8_t)!!(flag->sharp),
	    fplus=!!(uint8_t)(flag->plus),
	    fpos=!!(uint8_t)(flag->plus||flag->space);
	const char *conv_str=flag->cap?conv_btoX:conv_btox;
	uint8_t fsuffix;
	uint8_t newline[3];
	sum=0;
	if(flag->suffix||flag->eq){
		ext=0;
		p=newline;
		if(flag->minus){
			*(p++)='\\';
		}
		if(flag->eq){
			*(p++)='\r';
		}
		if(flag->suffix){
			*(p++)='\n';
		}
		fsuffix=(uint8_t)(p-newline);
	}else{
		ext=(ssize_t)flag_width(flag,0)-(fsharp?4:2)*(ssize_t)len;
		if(fpos&&len>1)
			ext-=(ssize_t)(len-1);
		if(!fminus&&ext>0){
			c_trywriteext((flag->zero)?'0':' ',ext);
		}
		fsuffix=0;
	}
	if(len){
		p=buf;
		endp=buf+n;
		for(datap=arg->addr;;){
			data=*datap;
			if(fsharp){
				*(p++)='0';
				*(p++)=(uint8_t)conv_str[16];
			}
			*(p++)=(uint8_t)conv_str[data>>4];
			*(p++)=(uint8_t)conv_str[data&15];
			if(fpos&&likely(len>1))
				*(p++)=fplus?',':' ';
			if(unlikely(!--len))
				break;
			if(unlikely(p>=endp)){
				c_trywrite(buf,n);
				p=buf;
				if(fsuffix){
					c_trywrite3(newline,(size_t)fsuffix,xfree(buf);return r);
				}
			}
			++datap;
		}
		if(likely(p>buf)){
			len=(size_t)(p-buf);
			c_trywrite(buf,len);
		}
	}
	if(fminus&&ext>0){
		c_trywriteext((flag->zero)?'0':' ',ext);
	}
	return sum;
}
// lcm(2,3,4,5)==60
ssize_t expr_converter_h(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	uint8_t *buf;
	ssize_t r;
	if(flag->suffix||flag->eq){
		r=2;
		if(flag->sharp)
			r+=2;
		if(flag->plus||flag->space)
			++r;
		if(flag->width_set&&flag->width){
			if(unlikely(mulo3(flag->width,(size_t)r,(size_t *)&r)))
				return SSIZE_MIN+2;
		}else {
			r<<=4;
		}
	}else {
		r=960;
	}
	buf=xmalloc((size_t)r);
	if(unlikely(!buf))
		return SSIZE_MIN+1;
	r=converter_hb(writer,fd,arg,flag,buf,(size_t)r);
	xfree(buf);
	return r;
}
expr_static_assert(EXPR_WCBUFSIZE>=4);
ssize_t expr_converter_escape(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	char *buf,*datap;
	size_t size,index,width;
	ssize_t r,sum,ext;
	size=flag->digit;
	sum=0;
	if(flag->suffix||flag->eq){
		uint8_t fsuffix;
		char newline[5];
		buf=newline;
		if(flag->sharp){
			*(buf++)='\"';
		}
		if(flag->minus){
			*(buf++)='\\';
		}
		if(flag->eq){
			*(buf++)='\r';
		}
		if(flag->suffix){
			*(buf++)='\n';
		}
		if(flag->sharp){
			*(buf++)='\"';
		}
		fsuffix=(uint8_t)(buf-newline);
		width=flag_width(flag,0);
		if(width-1>(size_t)SSIZE_MAX/4-1)
			width=32;
		buf=xmalloc(width<<2);
		if(unlikely(!buf))
			return SSIZE_MIN+1;
		datap=arg->addr;
		if(flag->sharp){
			c_trywrite3("\"",1,xfree(buf);return r);
		}
		while(size>width){
			r=(ssize_t)expr_strwrite(datap,width,buf,width<<2,&index);
			size-=index;
			datap+=index;
			index=(size_t)r;
			c_trywrite3(buf,r,xfree(buf);return r);
			c_trywrite3(newline,(size_t)fsuffix,xfree(buf);return r);
		}
		if(size){
			r=(ssize_t)expr_strwrite(datap,size,buf,width<<2,&index);
			c_trywrite3(buf,r,xfree(buf);return r);
		}
		if(flag->sharp){
			c_trywrite3("\"",1,xfree(buf);return r);
		}
		xfree(buf);
		return sum;
	}
	ext=(ssize_t)flag_width(flag,0);
	if((ext||flag->plus)&&!flag->minus){
		if(unlikely(size>(size_t)SSIZE_MAX/4))
			return SSIZE_MIN+2;
		index=size*4;
		// the C standard forces the formatter to pad with spaces or zeros before the conversion in output content, which the number of cannot be predicted here. assuming the worst case.
		buf=xmalloc(index+1);
		// '\1' ->'\\001'
		if(unlikely(!buf))
			return SSIZE_MIN+1;
		index=expr_strwrite(arg->addr,size,buf,index,&index);
		if(ext>(ssize_t)index)
			ext-=(ssize_t)index;
		else
			ext=0;
		if(flag->sharp){
			ext-=2;
		}
		if(ext>0){
			c_trywriteext3((flag->zero)?'0':' ',ext,xfree(buf);return r);
		}
		if(flag->sharp){
			c_trywrite3("\"",1,xfree(buf);return r);
		}
		c_trywrite3(buf,index,xfree(buf);return r);
		if(flag->sharp){
			c_trywrite3("\"",1,xfree(buf);return r);
		}
		xfree(buf);
		return sum;
	}
	if(flag->sharp){
		c_trywrite("\"",1);
	}
	if(likely(size)){
		if(size<(EXPR_WCBUFSIZE+3)/4)
			buf=xmalloc(size*4+1);
		else
			buf=xmalloc(EXPR_WCBUFSIZE);
		if(unlikely(!buf))
			return SSIZE_MIN+1;
		datap=arg->addr;
		for(;;){
			r=(ssize_t)expr_strwrite(datap,size,buf,EXPR_WCBUFSIZE,&index);
			// if buf has the size of initial_size*4, the redzone will never be used by expr_strwrite(). it is safe.
			c_trywrite3(buf,r,xfree(buf);return r);
			size-=index;
			if(unlikely(!size))
				break;
			datap+=index;
		}
		xfree(buf);
	}
	if(flag->sharp){
		c_trywrite("\"",1);
	}
	if(flag->minus){
		if(ext>sum){
			ext-=sum;
			c_trywriteext((flag->zero)?'0':' ',ext);
		}
	}
	return sum;
}
ssize_t expr_converter_base64_auto(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	ssize_t r,sum,ext,sz;
	sum=0;
	if(unlikely(!arg->str)){
		cwrite_common(flag->cap?"(NULL)":"(null)",6);
	}
	flag->digit=flag->digit_set?strnlen(arg->str,flag->digit):strlen(arg->str);
	flag->digit_set=1;
	return expr_converter_base64(writer,fd,arg,flag);
}
#define WCBUFSIZE_UP4 (((EXPR_WCBUFSIZE+3)/4)*4)
#define base64_size(x) ((((x)+2)/3)<<2)
ssize_t expr_converter_base64(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	char *buf,*datap;
	size_t size,index,width;
	ssize_t r,sum,ext;
	size=flag->digit;
	if(unlikely(size>(size_t)(SSIZE_MAX/4)*3-2))
		return SSIZE_MIN+2;
	index=base64_size(size);
	sum=0;
	if(flag->suffix||flag->eq){
		char *p;
		uint8_t fsuffix;
		char newline[3];
		p=newline;
		if(flag->minus){
			*(p++)='\\';
		}
		if(flag->eq){
			*(p++)='\r';
		}
		if(flag->suffix){
			*(p++)='\n';
		}
		fsuffix=(uint8_t)(p-newline);
		width=flag_width(flag,0);
		if(width-1>(size_t)SSIZE_MAX-4)
			width=76;
		buf=xmalloc(width+3);
		if(unlikely(!buf))
			return SSIZE_MIN+1;
		datap=arg->addr;
		ext=0;
		for(;;){
			r=(ssize_t)expr_strwrite64(datap,size,buf,width+3,&index);
			size-=index;
			datap+=index;
			index=(size_t)r;
			p=buf;
			if(ext){
				if((size_t)ext==width){
					c_trywrite3(newline,(size_t)fsuffix,xfree(buf);return r);
					//ext=0;
				}else if(index+(size_t)ext<=width){
					c_trywrite3(buf,index,xfree(buf);return r);
					ext+=(ssize_t)index;
					goto no_loop;
				}else {
					r=(ssize_t)(width-(size_t)ext);
					index-=(size_t)r;
					p+=r;
					c_trywrite3(buf,r,xfree(buf);return r);
					c_trywrite3(newline,(size_t)fsuffix,xfree(buf);return r);
					//ext=0;
				}
			}
			while(index>width){
				c_trywrite3(p,width,xfree(buf);return r);
				c_trywrite3(newline,(size_t)fsuffix,xfree(buf);return r);
				p+=width;
				index-=width;
			}
			if(index){
				c_trywrite3(p,index,xfree(buf);return r);
				ext=(ssize_t)index;
			}else
				ext=0;
no_loop:
			if(unlikely(!size))
				break;
		}
		xfree(buf);
		return sum;
	}
	ext=(ssize_t)flag_width(flag,0);
	if(ext>(ssize_t)index)
		ext-=(ssize_t)index;
	else
		ext=0;
	if(!flag->minus){
		if(ext>0){
			c_trywriteext((flag->zero)?'0':' ',ext);
		}
	}
	if(likely(size)){
		if(index<WCBUFSIZE_UP4)
			buf=xmalloc(index+1);
		else
			buf=xmalloc(WCBUFSIZE_UP4);
		if(unlikely(!buf))
			return SSIZE_MIN+1;
		datap=arg->addr;
		for(;;){
			r=(ssize_t)expr_strwrite64(datap,size,buf,WCBUFSIZE_UP4,&index);
			// if buf has the size of initial_index, the redzone will never be used by expr_strwrite64(). it is safe.
			c_trywrite3(buf,r,xfree(buf);return r);
			size-=index;
			if(unlikely(!size))
				break;
			datap+=index;
		}
		xfree(buf);
	}
	if(flag->minus){
		if(ext>0){
			c_trywriteext((flag->zero)?'0':' ',ext);
		}
	}
	return sum;
}
ssize_t expr_converter_c(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	ssize_t r,sum,ext,sz;
	sum=0;
#if !EXPR_BIG_ENDIAN
	cwrite_common(arg->cha,(ssize_t)1);
#else
	cwrite_common(arg->cha+(sizeof(expr_t)-1),(ssize_t)1);
#endif
}
ssize_t expr_converter_p(expr_writer_t writer,intptr_t fd,const union expr_argf *arg,struct expr_writeflag *flag){
	ssize_t r,sum,ext,sz;
	sum=0;
	if(!arg->addr){
		cwrite_common(flag->cap?"NULL":"null",(ssize_t)4);
	}
	return expr_converter_x81(writer,fd,arg,((void)(flag->sharp=1),flag));
}
#define fmtc_register(_act,_argc,_type,_op,...) {\
	.converter=(expr_converter_##_act),\
	.type=(_type),\
	.no_arg=(_argc?0:1),\
	.digit_check=(_argc==2?1:0),\
	.setcap=(\
			((_op)>=(uint8_t)'\x91'&&(_op)<=(uint8_t)'\x9f')||\
			((_op)>=(uint8_t)'\xb1'&&(_op)<=(uint8_t)'\xbf')||\
			((_op)>='A'&&(_op)<='Z'&&(_op)!='S'&&(_op)!='I'&&(_op)!='E')\
			?1:0),\
	.op={_op,##__VA_ARGS__},\
}
static const struct expr_writefmt expr_writefmts_default[]={
	fmtc_register(x81,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x81','x'),
	fmtc_register(x82,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x82','b'),
	fmtc_register(x83,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x83',(uint8_t)'\x93'),
	fmtc_register(x84,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x84',(uint8_t)'\x94'),
	fmtc_register(x85,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x85',(uint8_t)'\x95'),
	fmtc_register(x86,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x86',(uint8_t)'\x96'),
	fmtc_register(x87,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x87',(uint8_t)'\x97'),
	fmtc_register(x88,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x88',(uint8_t)'\x98','o'),
	fmtc_register(x89,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x89',(uint8_t)'\x99'),
	fmtc_register(x8a,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x8a',(uint8_t)'\x9a','u'),
	fmtc_register(x8b,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x8b'),
	fmtc_register(x8c,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x8c'),
	fmtc_register(x8d,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x8d'),
	fmtc_register(x8e,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x8e'),
	fmtc_register(x8f,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x8f'),

	fmtc_register(x81,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x91','X'),
	fmtc_register(x82,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x92','B'),
	fmtc_register(x8b,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x9b'),
	fmtc_register(x8c,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x9c'),
	fmtc_register(x8d,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x9d'),
	fmtc_register(x8e,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x9e'),
	fmtc_register(x8f,1,EXPR_FLAGTYPE_UNSIGNED,(uint8_t)'\x9f'),

	fmtc_register(s,1,EXPR_FLAGTYPE_ADDR,'s'),
	fmtc_register(immbinary,2,EXPR_FLAGTYPE_ADDR,'S'),
	fmtc_register(c,1,EXPR_FLAGTYPE_UNSIGNED,'c'),
	fmtc_register(d,1,EXPR_FLAGTYPE_SIGNED,'d'),
	fmtc_register(p,1,EXPR_FLAGTYPE_ADDR,'p'),
	fmtc_register(p,1,EXPR_FLAGTYPE_ADDR,'P'),
	fmtc_register(h,2,EXPR_FLAGTYPE_ADDR,'h'),
	fmtc_register(h,2,EXPR_FLAGTYPE_ADDR,'H'),
	fmtc_register(base64_auto,1,EXPR_FLAGTYPE_ADDR,'i'),
	fmtc_register(base64,2,EXPR_FLAGTYPE_ADDR,'I'),
	fmtc_register(escape,2,EXPR_FLAGTYPE_ADDR,'E'),
	fmtc_register(size,1,EXPR_FLAGTYPE_UNSIGNED,'m'),
	fmtc_register(size,1,EXPR_FLAGTYPE_UNSIGNED,'M'),

#if !(EXPR_FORMAT_NOFLOAT)
	fmtc_register(xa1,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xa1','a'),
	fmtc_register(xa2,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xa2'),
	fmtc_register(xa3,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xa3'),
	fmtc_register(xa4,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xa4'),
	fmtc_register(xa5,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xa5'),
	fmtc_register(xa6,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xa6'),
	fmtc_register(xa7,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xa7'),
	fmtc_register(xa8,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xa8'),
	fmtc_register(xa9,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xa9'),
	fmtc_register(xaa,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xaa','f'),
	fmtc_register(xab,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xab'),
	fmtc_register(xac,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xac'),
	fmtc_register(xad,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xad'),
	fmtc_register(xae,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xae'),
	fmtc_register(xaf,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xaf'),

	fmtc_register(xa1,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xb1','A'),
	fmtc_register(xa2,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xb2'),
	fmtc_register(xa3,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xb3'),
	fmtc_register(xa4,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xb4'),
	fmtc_register(xa5,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xb5'),
	fmtc_register(xa6,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xb6'),
	fmtc_register(xa7,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xb7'),
	fmtc_register(xa8,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xb8','O'),
	fmtc_register(xa9,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xb9'),
	fmtc_register(xaa,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xba','F'),
	fmtc_register(xab,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xbb'),
	fmtc_register(xac,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xbc'),
	fmtc_register(xad,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xbd'),
	fmtc_register(xae,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xbe'),
	fmtc_register(xaf,1,EXPR_FLAGTYPE_DOUBLE,(uint8_t)'\xbf'),

	fmtc_register(fe,1,EXPR_FLAGTYPE_DOUBLE,'e'),
	fmtc_register(g,1,EXPR_FLAGTYPE_DOUBLE,'g'),
	fmtc_register(g,1,EXPR_FLAGTYPE_DOUBLE,'G'),
#define FLTIDX(n) n
#else
#define FLTIDX(n) 0
#endif
};
const struct expr_ftable expr_ftable_default[1]={{
	.fmts=expr_writefmts_default,
	.fmts_size=arrsize(expr_writefmts_default),
	.c={
['q']=0,
['n']=EXPR_FMTC_WRITESIZE,
['N']=EXPR_FMTC_NEXTSAVED,
['r']=EXPR_FMTC_JUMP_INDEX,
['l']=EXPR_FMTC_LOOP,
['L']=EXPR_FMTC_LOOP_FORWARD,
['T']=EXPR_FMTC_DELIM,
//['t']=EXPR_FMTC_TAIL,
['k']=EXPR_FMTC_SETARR,
['Q']=EXPR_FMTC_EXITIF,
['@']=EXPR_FMTC_READ_FMTC,
['j']=EXPR_FMTC_JUMP,
['C']=EXPR_FMTC_READ_CONVERTER,
['J']=EXPR_FMTC_INC,
['D']=EXPR_FMTC_DEC,
['{']=EXPR_FMTC_PUSH,
['}']=EXPR_FMTC_POP,
['V']=EXPR_FMTC_SAVE,
['v']=EXPR_FMTC_EVAL,
['z']=EXPR_FMTC_FLUSH,
['%']=EXPR_FMTC_FPH,

['+']=EXPR_FPLUS,
[' ']=EXPR_FSPACE,
['-']=EXPR_FMINUS,
['#']=EXPR_FSHARP,
['0']=EXPR_FZERO,
['=']=EXPR_FEQ,
['?']=EXPR_FSAVED,
['&']=EXPR_FADDR,
['!']=EXPR_FCAP,
['~']=EXPR_FSUFFIX,
[',']=EXPR_FCOMMA,

[(uint8_t)'\x81']=1,['x']=1,
[(uint8_t)'\x82']=2,['b']=2,
[(uint8_t)'\x83']=3,[(uint8_t)'\x93']=3,
[(uint8_t)'\x84']=4,[(uint8_t)'\x94']=4,
[(uint8_t)'\x85']=5,[(uint8_t)'\x95']=5,
[(uint8_t)'\x86']=6,[(uint8_t)'\x96']=6,
[(uint8_t)'\x87']=7,[(uint8_t)'\x97']=7,
[(uint8_t)'\x88']=8,[(uint8_t)'\x98']=8,['o']=8,
[(uint8_t)'\x89']=9,[(uint8_t)'\x99']=9,
[(uint8_t)'\x8a']=10,[(uint8_t)'\x9a']=10,['u']=10,
[(uint8_t)'\x8b']=11,
[(uint8_t)'\x8c']=12,
[(uint8_t)'\x8d']=13,
[(uint8_t)'\x8e']=14,
[(uint8_t)'\x8f']=15,
[(uint8_t)'\x91']=16,['X']=16,
[(uint8_t)'\x92']=17,['B']=17,
[(uint8_t)'\x9b']=18,
[(uint8_t)'\x9c']=19,
[(uint8_t)'\x9d']=20,
[(uint8_t)'\x9e']=21,
[(uint8_t)'\x9f']=22,
['s']=23,
['S']=24,
['c']=25,
['d']=26,
['p']=27,
['P']=28,
['h']=29,
['H']=30,
['i']=31,
['I']=32,
['E']=33,
['m']=34,
['M']=35,
[(uint8_t)'\xa1']=FLTIDX(36),['a']=FLTIDX(36),
[(uint8_t)'\xa2']=FLTIDX(37),
[(uint8_t)'\xa3']=FLTIDX(38),
[(uint8_t)'\xa4']=FLTIDX(39),
[(uint8_t)'\xa5']=FLTIDX(40),
[(uint8_t)'\xa6']=FLTIDX(41),
[(uint8_t)'\xa7']=FLTIDX(42),
[(uint8_t)'\xa8']=FLTIDX(43),
[(uint8_t)'\xa9']=FLTIDX(44),
[(uint8_t)'\xaa']=FLTIDX(45),['f']=FLTIDX(45),
[(uint8_t)'\xab']=FLTIDX(46),
[(uint8_t)'\xac']=FLTIDX(47),
[(uint8_t)'\xad']=FLTIDX(48),
[(uint8_t)'\xae']=FLTIDX(49),
[(uint8_t)'\xaf']=FLTIDX(50),
[(uint8_t)'\xb1']=FLTIDX(51),['A']=FLTIDX(51),
[(uint8_t)'\xb2']=FLTIDX(52),
[(uint8_t)'\xb3']=FLTIDX(53),
[(uint8_t)'\xb4']=FLTIDX(54),
[(uint8_t)'\xb5']=FLTIDX(55),
[(uint8_t)'\xb6']=FLTIDX(56),
[(uint8_t)'\xb7']=FLTIDX(57),
[(uint8_t)'\xb8']=FLTIDX(58),['O']=FLTIDX(58),
[(uint8_t)'\xb9']=FLTIDX(59),
[(uint8_t)'\xba']=FLTIDX(60),['F']=FLTIDX(60),
[(uint8_t)'\xbb']=FLTIDX(61),
[(uint8_t)'\xbc']=FLTIDX(62),
[(uint8_t)'\xbd']=FLTIDX(63),
[(uint8_t)'\xbe']=FLTIDX(64),
[(uint8_t)'\xbf']=FLTIDX(65),
['e']=FLTIDX(66),
['g']=FLTIDX(67),
['G']=FLTIDX(68),
	},
	.fph='%',
	.digit='.',
	.bitwidth=':',
	.readarg='*',
	.readarg2='*',
	.bitwidth_addr='p',
	.bitwidth_size='z',
	.bitwidth_char='c',
	.bitwidth_short='h',
	.bitwidth_int='i',
	.bitwidth_long='l',
	.bitwidth_llong='q',
	.unused={0},
	.fph_set=1,
	.digit_set=1,
	.bitwidth_set=1,
	.readarg_set=1,
	.readarg2_set=1,
	.bitwidth_addr_set=1,
	.bitwidth_size_set=1,
	.bitwidth_char_set=1,
	.bitwidth_short_set=1,
	.bitwidth_int_set=1,
	.bitwidth_long_set=1,
	.bitwidth_llong_set=1,
	.unused_bf=0,
}};
#define scannum(base) \
	while(nptr<endp){\
		if(base<=10)\
			get=(uint8_t)*nptr-(uint8_t)'0';\
		else\
			get=expr_ntable(*nptr);\
		if(unlikely(get>=base))\
			goto out;\
		if(unlikely(mulo(r,base)))\
			goto out;\
		if(unlikely(addo(r,get)))\
			goto out;\
		++nptr;\
	}\
	goto out
static inline const char *internal_strtoz_10(const char *restrict nptr,const char *endp,ssize_t *restrict outval){
	size_t r=0;
	int neg=0;
	unsigned int get;
	if(likely(nptr<endp)){
		if(*nptr=='-'){
			++nptr;
			neg=1;
		}
	}
	scannum(10);
out:
	debug("result:%zd",(ssize_t)(neg?-r:r));
	*outval=(ssize_t)(neg?-r:r);
	return nptr;
}
/*
#define range_check(val,closed_min,open_max,onfalse) ({\
	uintptr_t register __val=(uintptr_t)(val);\
	if(unlikely(__val<(uintptr_t)(closed_min)||__val>=(uintptr_t)(open_max))){\
		onfalse;\
	}\
})
*/
#define range_checkn(val,closed_min,open_n,onfalse) ({\
	expr_static_diffable(val,closed_min);\
	if(unlikely(((uintptr_t)(val)-(uintptr_t)(closed_min))>=(uintptr_t)(open_n)*sizeof(*(val)))){\
		onfalse;\
	}\
})
/*
#define range_checkcn(val,closed_min,closed_n,onfalse) ({\
	if(unlikely((uintptr_t)((val)-(closed_min))>(uintptr_t)(closed_n))){\
		onfalse;\
	}\
})
*/

struct expr_vwritef_workspace {
	const char *_endp,*_fmt_old,*_fmt0;
	ssize_t _ret;
	union {
		ssize_t _v;
		size_t _uv;
	};
	const struct expr_writefmt *_wfp;
	const char *_delim;
	const char *_savefmt;
	size_t _delimsz;
	size_t _loop;
	size_t _index;
	struct expr_writeflag _flag[1];
	union {
		const union expr_argf *_arg_cur;
		union expr_argf _old;
		uintptr_t _aps;
		size_t *_ar;
		size_t _dlsz;
		const char *_d1;
	};
	union expr_argf _save;
	expr_ut _val,_mask;
	uint8_t _forward,_arrwid,_current,_next_saved,_r1,_r2;
};
#undef xmtl
#define xmtl mtl
ssize_t expr_vwriteft_r(expr_writer_t writer,intptr_t fd,const char *restrict fmt,size_t fmtlen,expr_argfetch_t arg,intptr_t addr,const struct expr_ftable *restrict table,const struct expr_memtool *restrict mtl){
	struct expr_vwritef_workspace *restrict wsp;
	if(unlikely(!fmtlen))
		return 0;
#define endp wsp->_endp
#define fmt_old wsp->_fmt_old
#define fmt0 wsp->_fmt0
#define ret wsp->_ret
#define v wsp->_v
#define uv wsp->_uv
#define wfp wsp->_wfp
#define flag wsp->_flag
#define delim wsp->_delim
#define d1 wsp->_d1
#define savefmt wsp->_savefmt
#define delimsz wsp->_delimsz
#define loop wsp->_loop
#define index wsp->_index
#define forward wsp->_forward
#define arrwid wsp->_arrwid
#define current wsp->_current
#define r1 wsp->_r1
#define r2 wsp->_r2
#define save wsp->_save
#define arg_cur wsp->_arg_cur
#define aps wsp->_aps
#define old wsp->_old
#define val wsp->_val
#define mask wsp->_mask
#define next_saved wsp->_next_saved
#define ar wsp->_ar
#define dlsz wsp->_dlsz
	wsp=xmalloc(sizeof(struct expr_vwritef_workspace));
	if(unlikely(!wsp)){
		return SSIZE_MIN+1;
	}
	endp=fmt+fmtlen;
	fmt0=fmt;
	ret=0;
	//delim=NULL;
	//tail=NULL;
	delimsz=0;
	//tailsz=0;
	loop=0;
	index=0;
	forward=0;
	arrwid=0;
	next_saved=0;
	savefmt=NULL;
#define wf_return(retval) {fmtlen=(size_t)(retval);xfree(wsp);return (ssize_t)fmtlen;}
#define wf_returnc(retval) {xfree(wsp);return (ssize_t)(retval);}
#define wf_trywrite(buf,sz) {\
	v=writer(fd,(buf),(size_t)(sz));\
	if(unlikely(v<0))\
		wf_return(v);\
	if(unlikely(v<(ssize_t)(sz))){\
		wf_returnc(TRUNC_CODE);\
	}\
	ret+=v;\
}
	if(unlikely(!table->fph_set)){
		wf_trywrite(fmt,fmtlen);
		goto end;
	}
	flag->mtl=mtl;
next:
	fmt_old=fmt;
	fmt=memchr(fmt,table->fph,(size_t)(endp-fmt));
	if(unlikely(!fmt)){
		loop=(size_t)(endp-fmt_old);
		wf_trywrite(fmt_old,loop);
		goto end;
	}
	v=(ssize_t)(fmt-fmt_old);
	if(v>0){
		wf_trywrite(fmt_old,v);
		fmt_old=fmt;
	}
#define fmt_inc_check ++fmt;\
	if(unlikely(fmt>=endp))\
		goto end
	fmt_inc_check;
	flag->bit=0;
#define fmt_setflag(_field) \
	flag->_field=1;\
	fmt_inc_check;\
	goto reflag
#define readflag_k() \
reflag:\
	switch(table->c[(uint8_t)*fmt]){\
		case EXPR_FPLUS:\
			fmt_setflag(plus);\
		case EXPR_FSPACE:\
			fmt_setflag(space);\
		case EXPR_FMINUS:\
			fmt_setflag(minus);\
		case EXPR_FSHARP:\
			fmt_setflag(sharp);\
		case EXPR_FZERO:\
			fmt_setflag(zero);\
		case EXPR_FEQ:\
			fmt_setflag(eq);\
		case EXPR_FSAVED:\
			fmt_setflag(saved);\
		case EXPR_FADDR:\
			fmt_setflag(addr);\
		case EXPR_FCAP:\
			fmt_setflag(cap);\
		case EXPR_FSUFFIX:\
			fmt_setflag(suffix);\
		case EXPR_FCOMMA:\
			fmt_setflag(comma);\
		default:\
			break;\
	}
	readflag_k();
//#define t_copy(_d,_s,T) *(T *)(_d)=*(T *)(_s)
//#define t_ocopy(_d,_s,T,_off) *(T *)((uintptr_t)(_d)+(_off))=*(T *)((uintptr_t)(_s)+(_off))
#define argnext1 ++index;debug("arg index to %zd",index)
#define argnext(N) index+=(size_t)(N);debug("arg index to %zd",index)
#define argback(N) index-=(size_t)(N);debug("arg index back to %zd",index)
#define goto_argfail {debug("arg failed");wf_return(SSIZE_MIN+3);}
#define goto_argfail1(e) {debug("arg failed");wf_return(e);}
#define type2wid_k(dest,type) \
	switch(type){\
		case EXPR_FLAGTYPE_ADDR:\
			dest=(uint8_t)sizeof(void *);\
			break;\
		case EXPR_FLAGTYPE_SSIZE:\
			dest=(uint8_t)sizeof(ssize_t);\
			break;\
		case EXPR_FLAGTYPE_SIZE:\
			dest=(uint8_t)sizeof(size_t);\
			break;\
		case EXPR_FLAGTYPE_DOUBLE:\
			dest=(uint8_t)sizeof(double);\
			break;\
		default:\
			dest=(uint8_t)sizeof(expr_t);\
			break;\
	}
#if !EXPR_BIG_ENDIAN
#define bit_copy_k(_d,_s,_bit) memcpy(_d,_s,_bit)
#else
#define bit_copy_k(_d,_s,_bit) memcpy((_d)+((uint8_t)sizeof(expr_ut)-(_bit)),_s,_bit);
#endif
#define argt_addr_k(type) \
	if(unlikely(flag->argsize>sizeof(union expr_argf)))\
		goto_argfail;\
	r1=(uint8_t)flag->argsize;\
	if(!r1){\
		type2wid_k(r1,type);\
	}\
	flag->argsize=(uint8_t)sizeof(void *);\
	mask=(EXPR_UMAX>>((int)sizeof(expr_ut)*8-(int)r1*8));\
	bit_copy_k(&val,__arg->addr,r1);\
	if(r1<(uint8_t)sizeof(expr_ut)){\
		if(type==EXPR_FLAGTYPE_SIGNED&&\
		((val)&((expr_ut)0x80u<<((r1-1)*8))))\
			val=(((expr_ut)-1)&~mask)|(val&mask);\
		else\
			val&=mask;\
	}
#define argt(_type) ({\
	register const union expr_argf *__arg;\
	if(next_saved){\
		__arg=&save;\
		--next_saved;\
	}else {\
		flag->type=(_type);\
		__arg=arg((ssize_t)index,flag,addr);\
		if(unlikely(!__arg)){\
			debug("cannot get arg[%zd]",index);\
			goto_argfail;\
		}\
	}\
	flag->addr?({argt_addr_k(_type);(const union expr_argf *)&val;}):__arg;\
})
#define arg1 argt(EXPR_FLAGTYPE_ADDR)
#define get_next_arg64(dest,dtype,_after,_type,_field,_afield) \
	if(table->readarg_set&&*fmt==table->readarg){\
		fmt_inc_check;\
		if(table->readarg2_set&&*fmt==table->readarg2){\
			dest=*argt(EXPR_FLAGTYPE_ADDR)->_afield;\
			fmt_inc_check;\
		}else\
			dest=argt(_type)->_field;\
		_after;\
		argnext1;\
	}else {\
		fmt_old=fmt;\
		fmt=internal_strtoz_10(fmt,endp,&v);\
		if(fmt>fmt_old){\
			dest=(dtype)v;\
			_after;\
			if(unlikely(fmt>=endp))\
				goto end;\
		}\
	}
	get_next_arg64(flag->width,size_t,flag->width_set=1,EXPR_FLAGTYPE_SIZE,zint,zaddr);
	if(table->digit_set&&*fmt==table->digit){
		fmt_inc_check;
		get_next_arg64(flag->digit,size_t,flag->digit_set=1,EXPR_FLAGTYPE_SIZE,zint,zaddr);
	}
	if(table->bitwidth_set&&*fmt==table->bitwidth){
		fmt_inc_check;
#define type_check(type,T) \
		if(table->bitwidth_##type##_set&&*fmt==table->bitwidth_##type){\
			flag->argsize=(uint8_t)sizeof(T);\
			flag->asop=(uint8_t)table->bitwidth_##type;\
			fmt_inc_check;\
		}
		type_check(addr,void *)
		else type_check(size,size_t)
		else type_check(char,char)
		else type_check(short,short)
		else type_check(int,int)
		else type_check(long,long)
#if defined(__SIZEOF_LONG_LONG__)||(defined(__STDC_VERSION__)&&(__STDC_VERSION__>=199901L))
		else type_check(llong,long long)
#endif
		else {
			get_next_arg64(flag->argsize,uint8_t,,EXPR_FLAGTYPE_SIZE,zint,zaddr);
		}
	}
	current=*(const uint8_t *)fmt;
current_get:
	flag->op=current;
	switch((r1=table->c[current])){
		case EXPR_FMTC_EXIT:
			goto end;
		case EXPR_FMTC_WRITESIZE:
#if !EXPR_BIG_ENDIAN
#define writesize0_k() memcpy(arg1->addr,&val,(size_t)v)
#else
#define writesize0_k() memcpy(arg1->addr,(const void *)&val+((size_t)sizeof(expr_ut)-(size_t)v),(size_t)v)
#endif
#define writesize_k() \
			debug("n=%zu",ret);\
			val=(expr_ut)(size_t)ret;\
			v=(ssize_t)flag->argsize;\
			if((size_t)v-(size_t)1>(size_t)sizeof(expr_ut)-(size_t)1)\
				v=(ssize_t)sizeof(expr_ut);\
			writesize0_k();\
			argnext1
			writesize_k();
			break;
		case EXPR_FMTC_NEXTSAVED:
			if(flag->width_set)
				next_saved=(uint8_t)flag->width;
			else if(flag->zero)
				next_saved=0;
			else
				next_saved=1;
			if(flag->digit_set){
				argnext(flag->digit);
			}
			break;
		case EXPR_FMTC_JUMP_INDEX:
#define nojump_if_zero_k(feq) \
			if(feq){\
				arg_cur=arg1;\
				argnext1;\
				if(flag->digit_set){\
					if(!(*arg_cur->uiaddr+=(expr_ut)flag->digit))\
						break;\
				}else {\
					if(!*arg_cur->uiaddr)\
						break;\
				}\
			}
			nojump_if_zero_k(flag->eq);
			if(flag->minus){
				index-=flag_width(flag,1);
			}else {
				index+=flag_width(flag,1);
			}
			debug("jumpto args[%zd]",index);
			break;
		case EXPR_FMTC_LOOP:
			loop=flag_width(flag,0);
			break;
		case EXPR_FMTC_LOOP_FORWARD:
			loop=flag_width(flag,0);
			forward=1;
			break;
		case EXPR_FMTC_DELIM:
#define setdlm(dlm,dsz) \
			dsz=flag_width(flag,0);\
			if(dsz){\
				dlm=fmt+1;\
				d1=dlm+dsz;\
				if(unlikely(d1>endp||d1<dlm))\
					goto_argfail;\
				fmt+=dsz;\
			}
#define write_dlm_k(_delim,_dlsz) ({\
	if(likely(_dlsz)){\
		if(flag->width_set&&likely(flag->width<=_dlsz)){\
			wf_trywrite(_delim,flag->width);\
		}else {\
			wf_trywrite(_delim,_dlsz);\
		}\
	}\
})
#define dlm_plus_k() ({\
	if(flag->digit_set){\
		dlsz=delimsz-flag->digit;\
		if(unlikely((ssize_t)dlsz<0))\
			dlsz=0;\
		aps=(uintptr_t)delim+(uintptr_t)flag->digit;\
		write_dlm_k((const char *)aps,dlsz);\
	}else {\
		write_dlm_k(delim,delimsz);\
	}\
})
			if(flag->plus){
				dlm_plus_k();
			}else if(flag->eq){
				delim=arg1->addr;
				argnext1;
				delimsz=flag_width(flag,flag->digit_set?strnlen(delim,flag->digit):strlen(delim));
			}else {
				setdlm(delim,delimsz);
			}
			break;
		//case EXPR_FMTC_TAIL:
		//	wf_return(SSIZE_MIN+5);
		//	break;
		case EXPR_FMTC_SETARR:
			arrwid=1;
			loop=flag_width(flag,1);
			break;
		case EXPR_FMTC_EXITIF:
			if(flag->plus){
				if(save.uint)
					goto end;
			}else {
				if(arg1->uint)
					goto end;
			}
			argnext1;
			break;
		case EXPR_FMTC_READ_FMTC:
			current=(uint8_t)arg1->uint;
			argnext1;
			goto current_get;
#define fmt_jumpto(target) range_checkn(fmt=(target),fmt0,fmtlen,goto_argfail)
		case EXPR_FMTC_JUMP:
			nojump_if_zero_k(flag->eq);
			if(flag->minus)
				d1=(const char *)((uintptr_t)fmt-(uintptr_t)flag_width(flag,0)+1);
			else
				d1=(const char *)((uintptr_t)fmt+(uintptr_t)flag_width(flag,0)+1);
			debug("jumpto fmt[%td]",d1-fmt0);
			fmt_jumpto(d1);
			goto continue_keepfmt;
		case EXPR_FMTC_READ_CONVERTER:
			wfp=(const struct expr_writefmt *)arg1->addr;
			argnext1;
			goto wfp_get;
		case EXPR_FMTC_INC:
			arg_cur=arg1;
			if(flag->width_set)
				*arg_cur->uiaddr*=flag->width;
			if(flag->digit_set)
				*arg_cur->uiaddr+=flag->digit;
			else
				++(*arg_cur->uiaddr);
			argnext1;
			break;
		case EXPR_FMTC_DEC:
			arg_cur=arg1;
			if(flag->width_set)
				*arg_cur->uiaddr/=flag->width;
			if(flag->digit_set)
				*arg_cur->uiaddr-=flag->digit;
			else
				--(*arg_cur->uiaddr);
			argnext1;
			break;
		case EXPR_FMTC_PUSH:
			if(unlikely(fmt>=endp))
				goto_argfail;
			savefmt=fmt+1;
			break;
		case EXPR_FMTC_POP:
			nojump_if_zero_k(flag->eq);
			if(unlikely(!savefmt))
				goto_argfail;
			if(flag->minus){
				index-=flag_width(flag,1);
			}else {
				index+=flag_width(flag,1);
			}
			fmt=savefmt;
			goto continue_keepfmt;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
		case EXPR_FMTC_SAVE:
			if(flag->zero){
				if(flag->digit_set){
					if(flag->plus)
						save.uint+=flag->digit;
					else
						save.uint=flag->digit;
				}else
					save.uint=0;
			}else {
				save.uint=*arg1->uiaddr;
				argnext1;
			}
			break;
		case EXPR_FMTC_EVAL:
			{
				old.uint=*arg1->uiaddr;
				switch(flag_width(flag,0)){
					case 0:
						old.uint=save.uint;
						break;
					case 1:
						old.uint+=save.uint;
						break;
					case 2:
						old.uint-=save.uint;
						break;
					case 3:
						old.uint*=save.uint;
						break;
					case 4:
						old.uint/=save.uint;
						break;
					case 5:
						old.uint%=save.uint;
						break;
					case 6:
						old.uint&=save.uint;
						break;
					case 7:
						old.uint^=save.uint;
						break;
					case 8:
						old.uint|=save.uint;
						break;
					case 9:
						old.uint<<=save.uint;
						break;
					case 10:
						old.uint>>=save.uint;
						break;
					case 11:
						old.uint=((expr_ut (*)(const union expr_argf *,intptr_t))save.addr)(&old,fd);
						break;
					case 12:
						old.uint=~old.uint;
						break;
					case 13:
						old.uint=-old.uint;
						break;
					case 14:
						save.uint=~save.uint;
						break;
					case 15:
						save.uint=-save.uint;
						break;
					case 16:
						save.uint=!save.uint;
						break;
					case 17:
						save.uint=!!save.uint;
						break;
					default:
						goto_argfail;
				}
				*arg1->uiaddr=old.uint;
				if(flag->eq)
					save.uint=old.uint;
			}
			argnext1;
			break;
		case EXPR_FMTC_FLUSH:
			v=writer(fd,NULL,flag->sharp?SIZE_MAX:(size_t)0);
			if(unlikely(v<0))
				wf_return(v);
			ret+=v;
			break;
		case EXPR_FMTC_FPH:
			wf_trywrite(&table->fph,1);
			break;
#pragma GCC diagnostic pop

#define fmt_repeat if(!loop)loop=1;for(;loop;--loop)
#define fmt_once(_arg) \
	v=wfp->converter(writer,fd,(_arg),flag);\
	if(unlikely(v<0))\
		wf_return(v);\
	ret+=v
#define fmt_dorepeat(_arg) \
	fmt_repeat {\
		fmt_once(_arg);\
		if(delimsz&&loop>1){\
			wf_trywrite(delim,delimsz);\
		}\
	}
#define fmt_dorepeat_fwd(_arg) \
	fmt_repeat {\
		arg_cur=(_arg);\
		if(unlikely(!arg_cur))\
			goto_argfail;\
		fmt_once(arg_cur);\
		if(delimsz&&loop>1){\
			wf_trywrite(delim,delimsz);\
		}\
		argnext1;\
	}
#define arrcase_k(type) \
	arrwid=(uint8_t)flag->argsize;\
	if(unlikely(arrwid>sizeof(union expr_argf)))\
		goto_argfail;\
	if(!arrwid){\
		type2wid_k(arrwid,type);\
	}\
	flag->argsize=(uint8_t)sizeof(void *);\
	aps=arg1->upint;\
	mask=(EXPR_UMAX>>((int)sizeof(expr_ut)*8-(int)arrwid*8));\
	r1=(uint8_t)(arrwid*8-1);\
	argnext1;\
	if(loop)for(;;){\
		bit_copy_k(&val,(const void *)aps,arrwid);\
		if(arrwid<(uint8_t)sizeof(expr_ut)){\
			if(type==EXPR_FLAGTYPE_SIGNED&&\
			((val>>r1)&(expr_ut)1))\
				val=(((expr_ut)-1)&~mask)|(val&mask);\
			else\
				val&=mask;\
		}\
		fmt_once((const union expr_argf *)&val);\
		if(delimsz&&loop>1){\
			wf_trywrite(delim,delimsz);\
		}\
		if(unlikely(!--loop))\
			break;\
		aps+=arrwid;\
	}
		default:
			--r1;
			if(unlikely(r1>=(uint8_t)table->fmts_size))
				goto_argfail1(SSIZE_MIN+3);
			wfp=table->fmts+r1;//r
wfp_get:
			if(unlikely(wfp->digit_check&&!flag->digit_set))
				goto_argfail1(SSIZE_MIN+4);
			if(wfp->setcap)
				flag->cap=1;
			if(wfp->no_arg){
				fmt_dorepeat(NULL);
			}else if(flag->comma){
				if(forward){
					fmt_repeat{
						argt(wfp->type);
						argnext1;
					}
					forward=0;
				}else {
					argt(wfp->type);
					argnext1;
				}
			}else if(flag->saved){
				fmt_dorepeat((const union expr_argf *)&save);
			}else if(arrwid){
				arrcase_k(wfp->type);
				arrwid=0;
			}else {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
				if(forward){
					fmt_dorepeat_fwd(argt(wfp->type));
					forward=0;
				}else {
					arg_cur=argt(wfp->type);
					fmt_dorepeat(arg_cur);
					argnext1;
				}
#pragma GCC diagnostic pop
			}
			break;
	}
	fmt_inc_check;
continue_keepfmt:
	goto next;
end:
	wf_return(ret);
#undef endp
#undef fmt_old
#undef fmt0
#undef ret
#undef v
#undef uv
#undef wfp
#undef flag
#undef delim
//#undef tail
#undef d1
#undef savefmt
#undef delimsz
//#undef tailsz
#undef loop
#undef index
#undef forward
#undef arrwid
#undef current
#undef r1
#undef r2
//#undef fmt_save
//#undef fmt_save_current
#undef save
#undef arg_cur
#undef aps
#undef old
#undef val
#undef mask
#undef next_saved
#undef ar
#undef dlsz
}
#undef arg1
#undef argt
#undef goto_argfail
#undef goto_argfail1
#undef fmt_setflag
#undef fmt_inc_check
#undef get_next_arg64
#undef argback
#undef argnext
#undef argnext1
#undef t_copy
#undef t_ocopy
#undef fmt_jumpto
#undef setdlm
#undef fmt_once
#undef fmt_repeat
#undef fmt_dorepeat
#undef fmt_op_cond
#undef wf_return
#undef wf_returnc
#undef wf_trywrite
#undef type_check
struct writef_args {
	const union expr_argf *base;
	size_t arglen;
};
static const union expr_argf *arr_arg(ssize_t index,const struct expr_writeflag *flag,intptr_t addr){
	struct writef_args *wa=(struct writef_args *)addr;
	const union expr_argf *r;
	if(unlikely((size_t)index>=wa->arglen))
		goto err;
	r=wa->base+index;
	debug("getting arg[%zd] (base=%p,len=%zu)=%p",(ssize_t)index,(void *)(uintptr_t)wa->base,wa->arglen,(void *)(uintptr_t)r);
	return r;
err:
	debug("getting arg[%zd] (base=%p,len=%zu)=NULL",index,(void *)(uintptr_t)wa->base,wa->arglen);
	return NULL;
}
ssize_t expr_writeft_r(expr_writer_t writer,intptr_t fd,const char *restrict fmt,size_t fmtlen,const union expr_argf *restrict args,size_t arglen,const struct expr_ftable *restrict table,const struct expr_memtool *restrict mtl){
	struct writef_args wa[1];
	wa->base=args;
	wa->arglen=arglen;
	return expr_vwriteft_r(writer,fd,fmt,fmtlen,arr_arg,(intptr_t)wa,table,mtl);
}
struct fmtarg {
	va_list ap;
	ssize_t index_old;
	union expr_argf save[1];
};
static const union expr_argf *ap_getarg(ssize_t index,const struct expr_writeflag *flag,intptr_t addr){
	struct fmtarg *restrict a=(struct fmtarg *)addr;
	int type=(int)flag->type;
	if(index==a->index_old){
		goto end;
	}
	if(unlikely(index!=a->index_old+1)){
		return NULL;
	}
	if(flag->addr){
		type=EXPR_FLAGTYPE_ADDR;
	}
	//a->save->uint=0;
	switch(type){
		case EXPR_FLAGTYPE_ADDR:
			a->save->addr=va_arg(a->ap,void *);
			debug("value:%p",a->save->addr);
			break;
		case EXPR_FLAGTYPE_EXPR_T:
			a->save->val=va_arg(a->ap,expr_t);
			debug("value:%" EXPR_FMTd,a->save->val);
			break;
		case EXPR_FLAGTYPE_SIGNED:
			switch(flag->argsize){
				case 1 ... sizeof(int):
					a->save->sint=(expr_it)va_arg(a->ap,int);
					break;
				default:
					a->save->sint=va_arg(a->ap,expr_it);
					break;
			}
			debug("value:%ld",a->save->sint);
			break;
		case EXPR_FLAGTYPE_UNSIGNED:
			switch(flag->argsize){
				case 1 ... sizeof(int)-1:
					a->save->uint=(expr_ut)(unsigned int)va_arg(a->ap,int);
					break;
				case sizeof(int):
					a->save->uint=(expr_ut)va_arg(a->ap,unsigned int);
					break;
				default:
					a->save->uint=va_arg(a->ap,expr_ut);
					break;
			}
			debug("value:%lu",a->save->uint);
			break;
		case EXPR_FLAGTYPE_SSIZE:
			a->save->tint=va_arg(a->ap,ssize_t);
			debug("value:%zd",a->save->tint);
			break;
		case EXPR_FLAGTYPE_SIZE:
			a->save->zint=va_arg(a->ap,size_t);
			debug("value:%zu",a->save->zint);
			break;
		case EXPR_FLAGTYPE_DOUBLE:
			a->save->dbl=va_arg(a->ap,double);
			debug("value:%lf",a->save->dbl);
			break;
		default:
			__builtin_unreachable();
	}
	++a->index_old;
end:
	return a->save;
}
#define ap_common(_start,_end,_table) \
	ssize_t r;\
	struct fmtarg a[1];\
	a->index_old=-1;\
	_start;\
	r=expr_vwriteft_r(writer,fd,fmt,fmtlen,ap_getarg,(intptr_t)a,_table,mtl);\
	_end
ssize_t expr_vapwriteft_r(expr_writer_t writer,intptr_t fd,const char *restrict fmt,size_t fmtlen,const struct expr_ftable *restrict table,const struct expr_memtool *restrict mtl,va_list ap){
	ap_common(va_copy(a->ap,ap),va_end(a->ap),table);
	return r;
}
ssize_t expr_apwriteft_r(expr_writer_t writer,intptr_t fd,const char *restrict fmt,size_t fmtlen,const struct expr_ftable *restrict table,const struct expr_memtool *restrict mtl,...){
	ap_common(va_start(a->ap,mtl),va_end(a->ap),table);
	return r;
}

ssize_t expr_memfd_write_wrapped(intptr_t fd,const void *buf,size_t size){
	struct expr_memfd *restrict mfd=(struct expr_memfd *)fd;
	size_t old_size;
	if(unlikely(size>(ssize_t)SSIZE_MAX)){
		return SSIZE_MIN+2;
	}
	old_size=size;
	if(unlikely(mfd->size<size)){
		size=mfd->size;
	}
	if(likely(size)){
		memcpy(mfd->buf,buf,size);
		mfd->buf+=size;
		mfd->size-=size;
	}
	return (ssize_t)old_size;
}
ssize_t expr_snwriteft_r(char *buf,size_t buflen,const char *restrict fmt,size_t fmtlen,const union expr_argf *restrict args,size_t arglen,const struct expr_ftable *restrict table,const struct expr_memtool *restrict mtl){
	struct writef_args wa[1];
	struct expr_memfd mfd[1];
	ssize_t r;
	mfd->buf=buf;
	mfd->size=buflen;
	wa->base=args;
	wa->arglen=arglen;
	r=expr_vwriteft_r(expr_memfd_write_wrapped,((intptr_t)mfd),fmt,fmtlen,arr_arg,(intptr_t)wa,table,mtl);
	if(unlikely(r<0))
		return r;
	if(unlikely((size_t)r>=buflen)){
		if(buflen)
			buf[buflen-1]=0;
	}else
		buf[r]=0;
	return r;
}
#define sp_common(_start,_end,_table) \
	struct expr_memfd mfd[1];\
	mfd->buf=buf;\
	mfd->size=buflen;\
	{\
		ap_common(_start,_end,_table);\
		if(unlikely(r<0))\
			return r;\
		if(unlikely((size_t)r>=buflen)){\
			if(buflen)\
				buf[buflen-1]=0;\
		}else\
			buf[r]=0;\
		return r;\
	}
#define writer expr_memfd_write_wrapped
#define fd ((intptr_t)mfd)
ssize_t expr_vsnprintft_r(char *buf,size_t buflen,const char *restrict fmt,size_t fmtlen,const struct expr_ftable *restrict table,const struct expr_memtool *restrict mtl,va_list ap){
	sp_common(va_copy(a->ap,ap),va_end(a->ap),table);
}
ssize_t expr_snprintft_r(char *buf,size_t buflen,const char *restrict fmt,size_t fmtlen,const struct expr_ftable *restrict table,const struct expr_memtool *restrict mtl,...){
	sp_common(va_start(a->ap,mtl),va_end(a->ap),table);
}
#undef writer
#undef fd
// libexpr will never provide sprintf()

#define opcheck(p) ((p)->op==EXPR_FIMM||((p)->op==EXPR_FCTL&&(p)->fmtc_code==EXPR_FMTC_FPH))
#define opti_write(_buf,sz) ({\
	r=expr_dmemfd_write_wrapped((intptr_t)dmfd,_buf,sz);\
	if(unlikely(r<0)){\
		if(dmfd->buf)\
			xfree(dmfd->buf);\
		return r;\
	}\
})
static ssize_t expr_ioptimize_r(struct expr_finst *restrict fip,void *newfip,const struct expr_memtool *restrict mtl){
	struct expr_memfd_dynamic dmfd[1];
	const struct expr_finst *endp;
	struct expr_finst *fip0;
	void *p;
	ssize_t r;
	fip0=(struct expr_finst *)fip;
	dmfd->mtl=mtl;
	for(;fip->op!=EXPR_FEND;){
		if(!opcheck(fip)){
			++fip;
			continue;
		}
		endp=fip+1;
		if(unlikely(endp->op==EXPR_FEND))
			break;
		if(!opcheck(endp)){
			fip+=2;
			continue;
		}
		do {
			++endp;
		}while(opcheck(endp));
		dmfd->buf=NULL;
		dmfd->index=0;
		dmfd->length=0;
		for(--endp;fip<endp;++fip){
			if(fip->op==EXPR_FIMM)
				opti_write(fip->imm_str,fip->imm_len);
			else
				opti_write(&fip->fph,1);
			fip->unused=1;
		}
		if(fip->op==EXPR_FIMM)
			opti_write(fip->imm_str,fip->imm_len);
		else
			opti_write(&fip->fph,1);
		if(dmfd->index<dmfd->length){
			p=xrealloc(dmfd->buf,dmfd->index);
			if(likely(p))
				fip->imm_str=p;
			else
				fip->imm_str=dmfd->buf;
		}
		else
			fip->imm_str=dmfd->buf;
		fip->imm_len=dmfd->index;
		fip->op=EXPR_FIMM;
		fip->shouldfree=1;
		++fip;
		continue;
	}
	fip=fip0;
	endp=fip0;
	for(;;++endp){
		if(!endp->unused){
			if(endp>fip)
				memcpy(fip,endp,sizeof(struct expr_finst));
			if(unlikely(fip->op==EXPR_FEND))
				break;
			++fip;
		}
	}
	r=(ssize_t)(fip-fip0+1);
	/*
	fip=xrealloc(fip0,(size_t)r*sizeof(struct expr_finst));
	if(likely(fip)){
		*(struct expr_finst **)newfip=(struct expr_finst *)fip;
	}else {
		*(struct expr_finst **)newfip=fip0;
	}
	*/
	*(struct expr_finst **)newfip=fip0;
	return r;
}
static ssize_t expr_ifillfields_r(struct expr_finst *restrict fip,void *newfip,const struct expr_memtool *restrict mtl){
	struct expr_finst *fip0;
	struct expr_finst *endp;
	ssize_t r;
	fip0=(struct expr_finst *)fip;
	endp=NULL;
	for(;fip->op!=EXPR_FEND;++fip){
		if(fip->op!=EXPR_FCTL)
			continue;
		switch(fip->fmtc_code){
			case EXPR_FMTC_PUSH:
				endp=fip;
				fip->unused=1;
				break;
			case EXPR_FMTC_POP:
				fip->popn=(size_t)(fip-endp)-1;
				break;
			default:
				break;
		}
	}
	fip=fip0;
	endp=fip0;
	for(;;++endp){
		if(!endp->unused){
			if(endp>fip)
				memcpy(fip,endp,sizeof(struct expr_finst));
			if(unlikely(fip->op==EXPR_FEND))
				break;
			++fip;
		}
	}
	r=(ssize_t)(fip-fip0+1);
	fip=xrealloc(fip0,(size_t)r*sizeof(struct expr_finst));
	if(likely(fip)){
		*(struct expr_finst **)newfip=(struct expr_finst *)fip;
	}else {
		*(struct expr_finst **)newfip=fip0;
	}
	return r;
}

#define newinst(tmp) ({\
	tmp=expr_xautoadd((void **)&p,&psize,&plength,sizeof(struct expr_finst),EXPR_EXPAND_SIZE,mtl);\
	if(!tmp)\
		reterr(SSIZE_MIN+1);\
	tmp->bit8=0;\
})
#define reterr(V) ({if(likely(p))xfree(p);return (V);})
#define addimm(immp,immlen) ({\
	newinst(tmp);\
	tmp->op=EXPR_FIMM;\
	tmp->imm_str=(immp);\
	tmp->imm_len=(immlen);\
	debug("imm len:%zu",tmp->imm_len);\
})

ssize_t expr_mkinstft_r(void *fip,const char *restrict fmt,size_t fmtlen,const struct expr_ftable *restrict table,int flag,const struct expr_memtool *restrict mtl){
	struct expr_finst *p=NULL,*tmp;
	size_t psize=0,plength=0;
	const char *endp,*fmt_old;
	const struct expr_writefmt *wfp;
	uint8_t r1,current,lptype=0,shouldoptimize=0,pushed=0;
	if(unlikely(!fmtlen))
		goto end;
	if(unlikely(!table->fph_set)){
		addimm(fmt,fmtlen);
		goto end;
	}
	endp=fmt+fmtlen;
next:
	fmt_old=fmt;
	fmtlen=(size_t)(endp-fmt);
	fmt=memchr(fmt,table->fph,fmtlen);
	if(unlikely(!fmt)){
		addimm(fmt_old,fmtlen);
		goto end;
	}
	fmtlen=(size_t)(fmt-fmt_old);
	if(fmtlen>0){
		addimm(fmt_old,fmtlen);
	}
#define fmt_inc_check ++fmt;\
	if(unlikely(fmt>=endp))\
		goto end
	fmt_inc_check;
	newinst(tmp);
	tmp->flag->bit=0;
#define fmt_setflag(_field) \
	tmp->flag->_field=1;\
	fmt_inc_check;\
	goto reflag
	readflag_k();
#define get_next_arg64(dest,dtype,_after,_type,_field,_afield,_read) \
	if(table->readarg_set&&*fmt==table->readarg){\
		fmt_inc_check;\
		dest=(dtype)0;\
		if(table->readarg2_set&&*fmt==table->readarg2){\
			tmp->read_##_read=2;\
			fmt_inc_check;\
		}else\
			tmp->read_##_read=1;\
		_after;\
	}else {\
		fmt_old=fmt;\
		fmt=internal_strtoz_10(fmt,endp,(ssize_t *)&fmtlen);\
		if(fmt>fmt_old){\
			dest=(dtype)fmtlen;\
			_after;\
			/*tmp->read_##_read=0;*/\
			if(unlikely(fmt>=endp)){\
				--psize;\
				goto end;\
			}\
		}else{\
			dest=(dtype)0;\
			tmp->read_##_read=3;\
		}\
	}
	get_next_arg64(tmp->flag->width,size_t,tmp->flag->width_set=1,EXPR_FLAGTYPE_SIZE,zint,zaddr,width);
	if(table->digit_set&&*fmt==table->digit){
		fmt_inc_check;
		get_next_arg64(tmp->flag->digit,size_t,tmp->flag->digit_set=1,EXPR_FLAGTYPE_SIZE,zint,zaddr,digit);
	}else
		tmp->read_digit=3;
	if(table->bitwidth_set&&*fmt==table->bitwidth){
		fmt_inc_check;
#define type_check(type,T) \
		if(table->bitwidth_##type##_set&&*fmt==table->bitwidth_##type){\
			tmp->flag->argsize=(uint8_t)sizeof(T);\
			tmp->flag->asop=(uint8_t)table->bitwidth_##type;\
			/*tmp->read_argsize=0;*/\
			fmt_inc_check;\
		}
		type_check(addr,void *)
		else type_check(size,size_t)
		else type_check(char,char)
		else type_check(short,short)
		else type_check(int,int)
		else type_check(long,long)
#if defined(__SIZEOF_LONG_LONG__)||(defined(__STDC_VERSION__)&&(__STDC_VERSION__>=199901L))
		else type_check(llong,long long)
#endif
		else {
			get_next_arg64(tmp->flag->argsize,uint8_t,,EXPR_FLAGTYPE_SIZE,zint,zaddr,argsize);
		}
	}/*else
		tmp->read_argsize=0;*/
	current=*(const uint8_t *)fmt;
	tmp->flag->op=current;
	switch((r1=table->c[current])){
		case EXPR_FMTC_MIN ... EXPR_FMTC_MAX:
			switch(r1){
				case EXPR_FMTC_EXIT:
				case EXPR_FMTC_WRITESIZE:
					break;
				case EXPR_FMTC_JUMP_INDEX:
					break;
				case EXPR_FMTC_LOOP:
				case EXPR_FMTC_LOOP_FORWARD:
					lptype=1;
					break;
				case EXPR_FMTC_DELIM:
					if(tmp->flag->eq||tmp->flag->plus)
						break;
					if(unlikely(tmp->read_width))
						reterr(SSIZE_MIN+3);
					tmp->imm_str=fmt+1;
					fmt=(const char *)((uintptr_t)tmp->imm_str+tmp->flag->width);
					if(unlikely((uintptr_t)fmt>(uintptr_t)endp||(uintptr_t)fmt<(uintptr_t)tmp->imm_str))
						reterr(SSIZE_MIN+3);
					--fmt;
					break;
				//case EXPR_FMTC_TAIL:
				//	break;
				case EXPR_FMTC_SETARR:
					lptype=2;
					break;
				case EXPR_FMTC_JUMP:
				case EXPR_FMTC_INC:
				case EXPR_FMTC_DEC:
				case EXPR_FMTC_PUSH:
					pushed=1;
					break;
				case EXPR_FMTC_POP:
					if(unlikely(!pushed))
						reterr(SSIZE_MIN+3);
					break;
				case EXPR_FMTC_FLUSH:
					break;
				case EXPR_FMTC_FPH:
					tmp->fph=table->fph;
					shouldoptimize=1;
					debug("fph:%d",(int)tmp->fph);
					break;
				default:
					debug("opcode %d is not supported now",(int)r1);
					// not supported now.
					reterr(SSIZE_MIN+5);
			}
			tmp->op=EXPR_FCTL;
			tmp->fmtc_code=r1;
			break;
		default:
			--r1;
			if(unlikely(r1>=(uint8_t)table->fmts_size))
				reterr(SSIZE_MIN+3);
			wfp=table->fmts+r1;//r
			if(unlikely(wfp->digit_check&&!tmp->flag->digit_set))
				reterr(SSIZE_MIN+4);
			if(wfp->setcap)
				tmp->flag->cap=1;
			tmp->flag->type=(uint64_t)wfp->type;
			if(wfp->no_arg){
				tmp->op=EXPR_FCOZ;
				tmp->converter=wfp->converter;
			}else if(tmp->flag->comma){
				tmp->op=EXPR_FCMA;
				tmp->flag->comma=0;
				tmp->converter=NULL;
			}else{
				switch(lptype){
					case 0:
						tmp->op=EXPR_FCON;
						break;
					case 1:
						tmp->op=EXPR_FCOL;
						lptype=0;
						break;
					case 2:
						tmp->op=EXPR_FCOA;
						lptype=0;
						break;
					default:
						__builtin_unreachable();
				}
				tmp->converter=wfp->converter;
			}
			break;
	}
	fmt_inc_check;
	goto next;
end:
	newinst(tmp);
	tmp->op=EXPR_FEND;
	if(shouldoptimize&&!(flag&EXPR_INOOPTIMIZE)){
		psize=(size_t)expr_ioptimize_r(p,&p,mtl);
		if(unlikely((ssize_t)psize<0)){
			expr_ifree_r(p,mtl);
			return (ssize_t)psize;
		}
	}else if(psize<plength){
		tmp=xrealloc(p,psize*sizeof(struct expr_finst));
		if(likely(tmp))
			p=tmp;
	}
	*(struct expr_finst **)fip=p;
	psize=(size_t)expr_ifillfields_r(p,&p,mtl);
	if(unlikely((ssize_t)psize<0)){
		expr_ifree_r(p,mtl);
		return (ssize_t)psize;
	}
	debug("end psize=%zu",psize);
	return (ssize_t)psize;
}
void expr_ifree_r(struct expr_finst *restrict fip,const struct expr_memtool *restrict mtl){
	struct expr_finst *fip0=(struct expr_finst *)fip;
	for(;fip->op!=EXPR_FEND;++fip){
		if(fip->shouldfree)
			xfree((void *)(uintptr_t)fip->imm_str);
	}
	xfree(fip0);
}

#define wf_return(V) return (V)
#define wf_returnc(V) return (V)
#define wf_trywrite(buf,sz) {\
	v=writer(fd,(buf),(size_t)(sz));\
	if(unlikely(v<0))\
		wf_return(v);\
	if(unlikely(v<(ssize_t)(sz))){\
		wf_returnc(TRUNC_CODE);\
	}\
	ret+=v;\
}
#define fmt_repeat if(!loop)loop=1;for(;loop;--loop)
#define fmt_once(_arg) \
	v=fip->converter(writer,fd,(_arg),flag);\
	if(unlikely(v<0))\
		wf_return(v);\
	ret+=v
#define fmt_dorepeat(_arg) \
	fmt_repeat {\
		fmt_once(_arg);\
		if(delimsz&&loop>1){\
			wf_trywrite(delim,delimsz);\
		}\
	}
#define fmt_dorepeat_fwd(_arg) \
	fmt_repeat {\
		arg_cur=(_arg);\
		if(unlikely(!arg_cur))\
			goto_argfail;\
		fmt_once(arg_cur);\
		if(delimsz&&loop>1){\
			wf_trywrite(delim,delimsz);\
		}\
		argnext1;\
	}
#define argnext1 ++index;debug("arg index to %zd",index)
//#define argnext(N) index+=(ssize_t)(N);debug("arg index to %zd",index)
//#define argback(N) index-=(ssize_t)(N);debug("arg index back to %zd",index)
#define goto_argfail {debug("arg failed");wf_return(SSIZE_MIN+3);}
#define goto_argfail1(e) {debug("arg failed");wf_return(e);}
#define argt(_type) ({\
	register const union expr_argf *__arg;\
	/*if(next_saved){\
		__arg=&save;\
		--next_saved;\
	}else*/ {\
		flag->type=(_type);\
		__arg=arg((ssize_t)index,flag,addr);\
		if(unlikely(!__arg)){\
			debug("cannot get arg[%zd]",index);\
			goto_argfail;\
		}\
	}\
	flag->addr?({argt_addr_k(_type);(const union expr_argf *)&val;}):__arg;\
})
#define arg1 argt(EXPR_FLAGTYPE_ADDR)
#define wdasync(field,dtype,type,ufield,uafield) switch(fip->read_##field){\
	case 0:\
		flag->field=(dtype)fip->flag->field;\
		break;\
	case 1:\
		flag->field=(dtype)argt(type)->ufield;\
		argnext1;\
		break;\
	case 2:\
		flag->field=(dtype)*arg1->uafield;\
		argnext1;\
		break;\
	case 3:\
		break;\
	default:\
		__builtin_unreachable();\
}
#define wdasync_ig0(field,dtype,type,ufield,uafield) switch(fip->read_##field){\
	case 0:\
		break;\
	case 1:\
		flag->field=(dtype)argt(type)->ufield;\
		argnext1;\
		break;\
	case 2:\
		flag->field=(dtype)*arg1->uafield;\
		argnext1;\
		break;\
	case 3:\
		break;\
	default:\
		__builtin_unreachable();\
}
#define wdasync_all(backup) \
	flag->bit=fip->flag->bit;\
	backup\
	wdasync(width,size_t,EXPR_FLAGTYPE_SIZE,zint,zaddr);\
	wdasync(digit,size_t,EXPR_FLAGTYPE_SIZE,zint,zaddr);\
	wdasync_ig0(argsize,uint64_t,EXPR_FLAGTYPE_SIZE,zint,zaddr)
#define setdlm(dlm,dsz) \
	dsz=fip->flag->width;\
	dlm=fip->imm_str
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wconditional-uninitialized"
ssize_t expr_vwritei_r(expr_writer_t writer,intptr_t fd,const struct expr_finst *restrict fip,expr_argfetch_t arg,intptr_t addr,const struct expr_memtool *restrict mtl){
	ssize_t ret,v;
	size_t loop;
	union {
		const union expr_argf *_arg_cur;
		uintptr_t _aps;
	} un;
	union {
		expr_ut _mask;
		size_t _dlsz;
	} un1;
#define arg_cur un._arg_cur
#define aps un._aps
#define mask un1._mask
#define dlsz un1._dlsz
	size_t index;
	const char *delim;
	size_t delimsz;
	struct expr_writeflag flag[1];
	expr_ut val;
	uint8_t type,arrwid,forward,r1;
	ret=0;
	loop=0;
	index=0;
	//delim=NULL;
	//tail=NULL;
	delimsz=0;
	//tailsz=0;
	forward=0;
	flag->mtl=mtl;
	for(;;++fip){
continue_keepfmt:
		switch(fip->op){
		case EXPR_FIMM:
			wf_trywrite(fip->imm_str,fip->imm_len);
			break;
		case EXPR_FCON:
			wdasync_all(type=(uint8_t)flag->type;);
			arg_cur=argt(type);
			fmt_once(arg_cur);
			argnext1;
			break;
		case EXPR_FCOL:
			wdasync_all(type=(uint8_t)flag->type;);
			if(forward){
				fmt_dorepeat_fwd(argt(type));
				forward=0;
			}else {
				arg_cur=argt(type);
				fmt_dorepeat(arg_cur);
				argnext1;
			}
			break;
		case EXPR_FCOA:
			wdasync_all(type=(uint8_t)flag->type;);
			arrcase_k(type);
			break;
		case EXPR_FCOZ:
			wdasync_all();
			fmt_dorepeat(NULL);
			break;
		case EXPR_FCMA:
			wdasync_all(type=(uint8_t)flag->type;);
			if(forward){
				fmt_repeat{
					argt(type);
					argnext1;
				}
				forward=0;
			}else {
				argt(type);
				argnext1;
			}
			break;
		case EXPR_FCTL:
			wdasync_all();
			switch(fip->fmtc_code){
				case EXPR_FMTC_EXIT:
					wf_return(ret);
				case EXPR_FMTC_WRITESIZE:
					writesize_k();
					break;
				case EXPR_FMTC_JUMP_INDEX:
					nojump_if_zero_k(flag->eq);
					if(flag->minus){
						index-=flag_width(flag,1);
					}else {
						index+=flag_width(flag,1);
					}
					break;
				case EXPR_FMTC_LOOP:
					loop=flag_width(flag,0);
					debug("loop=%zu",loop);
					break;
				case EXPR_FMTC_LOOP_FORWARD:
					loop=flag_width(flag,0);
					debug("loopf=%zu",loop);
					forward=1;
					break;
				case EXPR_FMTC_DELIM:
					if(flag->plus){
						dlm_plus_k();
					}else if(flag->eq){
						delim=arg1->addr;
						delimsz=flag_width(flag,flag->digit_set?strnlen(delim,flag->digit):strlen(delim));
						argnext1;
					}else {
						setdlm(delim,delimsz);
					}
					break;
				//case EXPR_FMTC_TAIL:
				//	setdlm(tail,tailsz);
				//	break;
				case EXPR_FMTC_SETARR:
					arrwid=1;
					loop=flag_width(flag,1);
					break;
				case EXPR_FMTC_JUMP:
					nojump_if_zero_k(flag->eq);
					if(flag->minus)
						fip-=flag_width(flag,0);
					else
						fip+=flag_width(flag,0);
					break;
				case EXPR_FMTC_INC:
					arg_cur=arg1;
					if(flag->width_set)
						*arg_cur->uiaddr*=flag->width;
					if(flag->digit_set)
						*arg_cur->uiaddr+=flag->digit;
					else
						++(*arg_cur->uiaddr);
					argnext1;
					break;
				case EXPR_FMTC_DEC:
					arg_cur=arg1;
					if(flag->width_set)
						*arg_cur->uiaddr/=flag->width;
					if(flag->digit_set)
						*arg_cur->uiaddr-=flag->digit;
					else
						--(*arg_cur->uiaddr);
					argnext1;
					break;
				case EXPR_FMTC_PUSH:
					// will not use a variable to save
					// the pointer, for saving stack
					// memory.
					break;
				case EXPR_FMTC_POP:
					nojump_if_zero_k(flag->eq);
					if(flag->minus){
						index-=flag_width(flag,1);
					}else {
						index+=flag_width(flag,1);
					}
					debug("fip-=%zu",fip->popn);
					fip-=fip->popn;
					goto continue_keepfmt;
				case EXPR_FMTC_FLUSH:
					v=writer(fd,NULL,flag->sharp?SIZE_MAX:(size_t)0);
					if(unlikely(v<0))
						wf_return(v);
					ret+=v;
					break;
				case EXPR_FMTC_FPH:
					wf_trywrite(&fip->fph,1);
					break;
				default:
					debug("opcode %d is not supported now",(int)fip->fmtc_code);
					// not supported now.
					goto_argfail1(SSIZE_MIN+5);
			}
			break;
		case EXPR_FEND:
			wf_return(ret);
		default:
			__builtin_unreachable();
	}
	}
}
#pragma GCC diagnostic pop
ssize_t expr_writei_r(expr_writer_t writer,intptr_t fd,const struct expr_finst *restrict fip,const union expr_argf *restrict args,size_t arglen,const struct expr_memtool *restrict mtl){
	struct writef_args wa[1];
	wa->base=args;
	wa->arglen=arglen;
	return expr_vwritei_r(writer,fd,fip,arr_arg,(intptr_t)wa,mtl);
}
#define iap_common(_start,_end) \
	ssize_t r;\
	struct fmtarg a[1];\
	a->index_old=-1;\
	_start;\
	r=expr_vwritei_r(writer,fd,fip,ap_getarg,(intptr_t)a,mtl);\
	_end
ssize_t expr_vapwritei_r(expr_writer_t writer,intptr_t fd,const struct expr_finst *restrict fip,const struct expr_memtool *restrict mtl,va_list ap){
	iap_common(va_copy(a->ap,ap),va_end(a->ap));
	return r;
}
ssize_t expr_apwritei_r(expr_writer_t writer,intptr_t fd,const struct expr_finst *restrict fip,const struct expr_memtool *restrict mtl,...){
	iap_common(va_start(a->ap,mtl),va_end(a->ap));
	return r;
}
ssize_t expr_snwritei_r(char *buf,size_t buflen,const struct expr_finst *restrict fip,const union expr_argf *restrict args,size_t arglen,const struct expr_memtool *restrict mtl){
	struct writef_args wa[1];
	struct expr_memfd mfd[1];
	ssize_t r;
	mfd->buf=buf;
	mfd->size=buflen;
	wa->base=args;
	wa->arglen=arglen;
	r=expr_vwritei_r(expr_memfd_write_wrapped,((intptr_t)mfd),fip,arr_arg,(intptr_t)wa,mtl);
	if(unlikely(r<0))
		return r;
	if(unlikely((size_t)r>=buflen)){
		if(buflen)
			buf[buflen-1]=0;
	}else
		buf[r]=0;
	return r;
}
#define isp_common(_start,_end,_table) \
	struct expr_memfd mfd[1];\
	mfd->buf=buf;\
	mfd->size=buflen;\
	{\
		iap_common(_start,_end);\
		if(unlikely(r<0))\
			return r;\
		if(unlikely((size_t)r>=buflen)){\
			if(buflen)\
				buf[buflen-1]=0;\
		}else\
			buf[r]=0;\
		return r;\
	}
#define writer expr_memfd_write_wrapped
#define fd ((intptr_t)mfd)
ssize_t expr_vsnprinti_r(char *buf,size_t buflen,const struct expr_finst *restrict fip,const struct expr_memtool *restrict mtl,va_list ap){
	isp_common(va_copy(a->ap,ap),va_end(a->ap),table);
}
ssize_t expr_snprinti_r(char *buf,size_t buflen,const struct expr_finst *restrict fip,const struct expr_memtool *restrict mtl,...){
	isp_common(va_start(a->ap,mtl),va_end(a->ap),table);
}
#undef writer
#undef fd

#undef xmtl
#define xmtl dmfd->mtl
ssize_t expr_dmemfd_write_wrapped(intptr_t fd,const void *buf,size_t size){
	struct expr_memfd_dynamic *restrict dmfd=(struct expr_memfd_dynamic *)fd;
	size_t ava;
	if(unlikely(size>(ssize_t)SSIZE_MAX)){
		return SSIZE_MIN+2;
	}
	ava=dmfd->length-dmfd->index;
	if(unlikely(ava<size)){
		void *p;
		ava=dmfd->index+size+dmfd->length/4+EXPR_BUFSIZE_INITIAL;
		p=xrealloc(dmfd->buf,ava);
		if(unlikely(!p)){
			return SSIZE_MIN+1;
		}
		dmfd->buf=p;
		dmfd->length=ava;
		memcpy((char *)dmfd->buf+dmfd->index,buf,size);
		dmfd->index+=size;
	}else if(likely(size)){
		memcpy((char *)dmfd->buf+dmfd->index,buf,size);
		dmfd->index+=size;
	}
	return (ssize_t)size;
}
static inline const char *internal_strtom_10(const char *restrict nptr,const char *endp,size_t *restrict outval){
	uint64_t r=0;
	unsigned int get;
	scannum(10);
out:
	debug("result:%lu",r);
	if(nptr<endp){
		switch(*nptr){
			case 'B':
			case 'b':
				++nptr;
				break;
#define setdim(d,n) \
			case (d):\
			case (d)^32:\
				++nptr;\
				if(likely(r<=(UINT64_MAX>>(n))))\
					r<<=(n);\
				else{\
					*outval=SSIZE_MAX;\
					return nptr;\
				}\
				break
			setdim('K',10);
			setdim('M',20);
			setdim('G',30);
			setdim('T',40);
			setdim('P',50);
			setdim('E',60);
			default:
				break;
		}
	}
	*outval=(size_t)r;
	return nptr;
}
static inline const char *internal_strtos(const char *nptr,const char *endp,const char *c,char *restrict out,size_t *restrict outval){
	size_t outlen=(size_t)(endp-nptr);
	if(c){
		const char *r;
		r=memchr(nptr,*c,outlen);
		if(r)
			outlen=(size_t)(r-nptr);

	}
	if(!out){
		if(outval)
			*outval=outlen;
		return nptr+outlen;
	}
	debug("outlen=%zu",outlen);
	if(outval){
		if(*outval){
			if(outlen>*outval){
				outlen=*outval;
			}
			memcpy(out,nptr,outlen);
			if(outlen<*outval){
				out[outlen]=0;
				*outval=outlen;
			}else {
				out[outlen-1]=0;
			}
		}
	}else {
		memcpy(out,nptr,outlen);
	}
	return nptr+outlen;
}
static inline const char *wrapped_strtof(const char *nptr,const char *endp,double *restrict outval,const struct expr_memtool *restrict mtl){
	size_t len;
	double r;
	r=expr_internal_strtod_mtl_force(nptr,(size_t)(endp-nptr),&len,mtl);
	if(unlikely(!len))
		return nptr;
	*outval=r;
	return nptr+len;
}
static inline const char *internal_strtoz_x(const char *restrict nptr,const char *endp,expr_it *restrict outval){
	expr_ut r=0;
	unsigned int get;
	scannum(16);
out:
	debug("result:%zd",(expr_it)r);
	*outval=(expr_it)r;
	return nptr;
}
static inline const char *internal_strtoz_o(const char *restrict nptr,const char *endp,expr_it *restrict outval){
	expr_ut r=0;
	unsigned int get;
	scannum(8);
out:
	debug("result:%zd",(expr_it)r);
	*outval=(expr_it)r;
	return nptr;
}
static inline const char *internal_strtoz_oux(const char *restrict nptr,const char *endp,expr_it *restrict outval,int allowneg){
	const char *n0=nptr;
	expr_ut r=0;
	int neg=0,base=0;
	unsigned int get;
	if(allowneg&&nptr<endp&&*nptr=='-'){
		++nptr;
		neg=1;
	}
	if(nptr<endp&&*nptr=='0'){
		++nptr;
		if(nptr<endp&&*nptr=='x'){
			++nptr;
			base=2;
		}else
			base=1;
	}
	if(unlikely(nptr>=endp)){
		debug("result:?");
		return n0;
	}
	switch(base){
		case 0:
			if(unlikely((uint8_t)*nptr-(uint8_t)'0'>=(uint8_t)10))
				return n0;
			break;
		case 1:
			if(unlikely((uint8_t)*nptr-(uint8_t)'0'>=(uint8_t)8))
				return n0;
			break;
		case 2:
			if(unlikely(expr_ntable(*nptr)>=(uint8_t)16))
				return n0;
			break;
		default:
			__builtin_unreachable();
	}
	switch(base){
		case 0:
			scannum(10);
		case 1:
			scannum(8);
		case 2:
			scannum(16);
		default:
			__builtin_unreachable();
	}
out:
	debug("result:%zd,nptr:%p",(expr_it)(neg?-r:r),(void *)(uintptr_t)nptr);
	*outval=(expr_it)(neg?-r:r);
	return nptr;
}
size_t expr_sscanf_r(const char *str,size_t len,const char *fmt,size_t fmtlen,const union expr_argf *restrict args,size_t addrlen,const struct expr_memtool *restrict mtl){
	const char *p,*str0=str,*fend=fmt+fmtlen,*end=str+len;
	const union expr_argf *aend=args+addrlen;
	void *a;
	size_t r,n=0;
	union {
		ssize_t _zi;
		size_t _zu;
		expr_it _ei;
		expr_ut _eu;
		double _dbl;
		char _ch;
	} un;
#define zu un._zu
#define zi un._zi
//#define eu un._eu
#define ei un._ei
#define dbl un._dbl
#define ch un._ch
next:
	p=memchr(fmt,'%',fmtlen);
	debug("memchr=%p",(void *)(uintptr_t)p);
	if(!p){
		return n;
	}
	r=(size_t)(p-fmt);
	debug("r=%zu,len=%zu,*fmt=%c,*str=%c",r,len,*fmt,*str);
	if(r){
		if(unlikely(len<r||memcmp(fmt,str,r)||p+1==fend)){
			return n;
		}
		debug("memcmp ok");
		str+=r;
		len-=r;
		fmt=p;
		fmtlen-=r;
	}
	++p;
#define do_scan(scanner,write) \
			if(unlikely(args>=aend))\
				return n;\
			fmt=p+1;\
			fmtlen=(size_t)(fend-fmt);\
			scanner;\
			if(unlikely(p==str))\
				return n;\
			str=p;\
			len=(size_t)(end-str);\
			a=args->addr;\
			++args;\
			if(a){\
				write;\
			}\
			++n;\
			goto next
	switch(*p){
		case '%':
			if(unlikely(*str!='%'))
				return n;
			fmt=p+1;
			fmtlen=(size_t)(fend-fmt);
			++str;
			--len;
			goto next;
		case 'i':
			fmt=p+1;
			fmtlen=(size_t)(fend-fmt);
			goto next;
		case 'n':
			if(unlikely(args>=aend))
				return n;
			fmt=p+1;
			fmtlen=(size_t)(fend-fmt);
			a=args->addr;
			++args;
			if(a)
				*(ssize_t *)a=str-str0;
			++n;
			goto next;
		case 's':
			if(unlikely(args+1>=aend))
				return n;
			fmt=p+1;
			fmtlen=(size_t)(fend-fmt);
			p=(fmtlen?fmt:NULL);
			str=internal_strtos(str,end,p,args->addr,args[1].addr);
			args+=2;
			++n;
			goto next;
		case 'C':
			do_scan(zi=(ssize_t)(unsigned char)*str;p=str+1,*(ssize_t *)a=zi);
		case 'c':
			do_scan(ch=*str;p=str+1,*(char *)a=ch);
		case 'f':
			do_scan(p=wrapped_strtof(str,end,&dbl,mtl),*(double *)a=dbl);
		case 'd':
			do_scan(p=internal_strtoz_oux(str,end,&ei,1),*(expr_it *)a=ei);
		case 'u':
			do_scan(p=internal_strtoz_oux(str,end,&ei,0),*(expr_it *)a=ei);
		case 'x':
			do_scan(p=internal_strtoz_x(str,end,&ei),*(expr_it *)a=ei);
		case 'o':
			do_scan(p=internal_strtoz_o(str,end,&ei),*(expr_it *)a=ei);
		case 'm':
			do_scan(p=internal_strtom_10(str,end,&zu),*(size_t *)a=zu);
		default:
			return n;
	}
}
EXPR_LICENSE("GPL-3.0-or-later");
